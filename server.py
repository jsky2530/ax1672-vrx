#!/usr/bin/env python3
"""AX1672 receiver control and a bounded, latest-frame MJPEG viewer. GPL-2.0-only."""
import argparse
import collections
import hmac
import http.cookies
import json
import os
from pathlib import Path
import queue
import secrets
import shutil
import signal
import socket
import struct
import subprocess
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlsplit

ROOT = Path(__file__).resolve().parent
BANDS = {
    'A': [5865,5845,5825,5805,5785,5765,5745,5725],
    'B': [5733,5752,5771,5790,5809,5828,5847,5866],
    'E': [5705,5685,5665,5645,5885,5905,5925,5945],
    'F': [5740,5760,5780,5800,5820,5840,5860,5880],
    'R': [5658,5695,5732,5769,5806,5843,5880,5917],
    'L': [5362,5399,5436,5473,5510,5547,5584,5621],
}


def device_info():
    devices = []
    for p in Path('/sys/bus/usb/devices').iterdir():
        try:
            if (p/'idVendor').read_text().strip() != '0e8d' or (p/'idProduct').read_text().strip() != '7961':
                continue
            bus, addr = int((p/'busnum').read_text()), int((p/'devnum').read_text())
            node = f'/dev/bus/usb/{bus:03d}/{addr:03d}'
            drivers = [(x/'driver').resolve().name for x in p.glob('*:*') if (x/'driver').exists()]
            devices.append(dict(id='0e8d:7961', speed=(p/'speed').read_text().strip(),
                                accessible=os.access(node, os.R_OK|os.W_OK), drivers=drivers, node=node))
        except (OSError, ValueError):
            continue
    return devices


class Recorder:
    def __init__(self, directory, demo=False):
        ffmpeg = os.environ.get('IMAGEIO_FFMPEG_EXE') or shutil.which('ffmpeg')
        if not ffmpeg:
            from imageio_ffmpeg import get_ffmpeg_exe
            ffmpeg = get_ffmpeg_exe()
        self.path = directory / (('demo-' if demo else '')+time.strftime('%Y%m%d-%H%M%S')+'-'+secrets.token_hex(2)+'.mp4')
        self.temporary = self.path.with_suffix('.partial')
        self.queue = queue.Queue(maxsize=60)
        self.dropped = 0
        self.error = ''
        self.log = self.path.with_suffix('.log').open('wb')
        self.process = subprocess.Popen([ffmpeg, '-hide_banner', '-loglevel', 'error', '-y',
            '-use_wallclock_as_timestamps', '1', '-f', 'mjpeg', '-i', 'pipe:0', '-an',
            '-c:v', 'libx264', '-preset', 'ultrafast', '-pix_fmt', 'yuv420p', '-fps_mode', 'vfr',
            '-movflags', '+faststart', '-f', 'mp4', str(self.temporary)], stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, stderr=self.log)
        self.thread = threading.Thread(target=self.write, daemon=True)
        self.thread.start()

    def write(self):
        try:
            while True:
                data = self.queue.get()
                if data is None:
                    break
                self.process.stdin.write(data)
                self.process.stdin.flush()
        except (BrokenPipeError, OSError) as exc:
            self.error = str(exc)
        finally:
            try:
                self.process.stdin.close()
            except OSError:
                pass

    def push(self, data):
        if self.error:
            return
        try:
            self.queue.put_nowait(data)
        except queue.Full:
            self.dropped += 1

    def close(self):
        if self.thread.is_alive():
            try:
                self.queue.put(None, timeout=2)
            except queue.Full:
                self.process.terminate()
        self.thread.join(timeout=3)
        try:
            code = self.process.wait(timeout=12)
        except subprocess.TimeoutExpired:
            self.process.kill()
            code = self.process.wait()
        self.log.close()
        if code or self.error:
            raise RuntimeError('녹화 저장 실패: '+self.path.with_suffix('.log').name)
        os.replace(self.temporary,self.path)
        return self.path.name


class ReceiverService:
    def __init__(self):
        self.lock = threading.RLock()
        self.operations = threading.RLock()
        self.condition = threading.Condition(self.lock)
        self.proc = None
        self.reader_threads = []
        self.jpg = b''
        self.sequence = 0
        self.frame_time = 0.
        self.telemetry_time = 0.
        self.frame_history=collections.deque(maxlen=240)
        self.status = {'running': False, 'locked': False, 'error': ''}
        self.config = {'frequency': 5800, 'mode': 'analog', 'rate':20, 'gain':8, 'chain':0, 'diversity':0, 'fps':60, 'comb':True, 'auto_gain':True, 'gain_follow':False}
        self.logs = collections.deque(maxlen=40)
        self.recorder = None
        self.scan_stop = threading.Event()
        self.scan = {'active': False, 'results': [], 'index':0, 'total':0}

    def snapshot(self):
        with self.lock:
            now = time.monotonic()
            live = bool(self.proc and self.proc.poll() is None)
            age = None if not self.frame_time else round(now-self.frame_time, 2)
            status = {**self.status, 'running': live, 'frame_age': age,
                      'video_live': live and age is not None and age < 1.5,
                      'stream_fps': (len(self.frame_history)-1)/(self.frame_history[-1]-self.frame_history[0]) if len(self.frame_history)>1 and self.frame_history[-1]>self.frame_history[0] and live and age is not None and age < 1.5 else 0,
                      'config': dict(self.config), 'scan': {**self.scan, 'results': list(self.scan['results'])},
                      'recording': self.recorder.path.name if self.recorder else None,
                      'record_error': self.recorder.error if self.recorder else '',
                      'record_drops': self.recorder.dropped if self.recorder else 0,
                      'logs': list(self.logs)}
        status['devices'] = device_info()
        status['files'] = [p.name for p in sorted((ROOT/'recordings').glob('*.mp4'),reverse=True)][:30]
        return status

    @staticmethod
    def validate(data):
        cfg = dict(frequency=int(data.get('frequency',5800)), mode=str(data.get('mode','analog')),
                   rate=int(data.get('rate',20)), gain=int(data.get('gain',8)), chain=int(data.get('chain',0)),
                   diversity=int(data.get('diversity',0)),fps=int(data.get('fps',60)),comb=data.get('comb',True),auto_gain=data.get('auto_gain',True),gain_follow=data.get('gain_follow',False))
        if not 5362 <= cfg['frequency'] <= 5945 or cfg['mode'] not in ('analog','hdzero','hdzero-narrow','demo') or cfg['rate'] not in (20,40) or not 0<=cfg['gain']<=15 or cfg['chain'] not in (0,1) or cfg['diversity'] not in (0,1,2,3) or cfg['fps'] not in (30,60,120) or not isinstance(cfg['comb'],bool) or not isinstance(cfg['auto_gain'],bool) or not isinstance(cfg['gain_follow'],bool):
            raise ValueError('주파수 또는 수신 설정 범위를 확인하세요.')
        if cfg['diversity'] and cfg['mode']=='demo':raise ValueError('합성 데모는 단일 경로입니다.')
        if cfg['mode'] != 'analog' or cfg['diversity']: cfg['rate'] = 40
        return cfg

    def start(self, data):
        cfg = self.validate(data)
        self.scan_stop.set()
        with self.operations:
            self._stop()
            # Pi 5 dual-chain capture needs USB bursts; verify the exact AX1672
            # descriptor before applying the volatile setting after each replug.
            try:
                pi5 = 'Raspberry Pi 5' in Path('/proc/device-tree/model').read_text()
            except OSError:
                pi5 = False
            if cfg['diversity'] and pi5 and os.environ.get('VRX_PI_USB_BURST','1') != '0':
                result = subprocess.run([str(ROOT/'scripts/setup-pi5-burst.py')],
                    capture_output=True, text=True, timeout=20)
                if result.returncode:
                    raise RuntimeError(result.stderr.strip() or 'Pi USB burst setup failed')
            args = [str(ROOT/'build/app/ax1672_rx'), '--frequency', str(cfg['frequency']*1000000),
                    '--rate', str(cfg['rate']*1000000), '--gain',str(cfg['gain']), '--chain',str(cfg['chain']),
                    '--diversity',str(cfg['diversity']),'--fps',str(cfg['fps'])]
            if not cfg['comb']:args.append('--no-comb')
            if not cfg['auto_gain']:args.append('--no-agc')
            if cfg['gain_follow']:args.append('--gain-follow')
            if cfg['mode'].startswith('hdzero'): args.append('--hdz')
            if cfg['mode']=='hdzero-narrow': args.append('--narrow')
            if cfg['mode']=='demo': args += ['--replay',str(ROOT/'artifacts/test-ntsc.cs16')]
            with self.lock:
                self.jpg=b''; self.frame_time=0; self.frame_history.clear();self.config=cfg
                self.status={'running':True,'locked':False,'error':''}; self.telemetry_time=0
                self.proc=subprocess.Popen(args,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,bufsize=0)
                proc=self.proc
                self.reader_threads=[threading.Thread(target=self.frames,args=(proc,),daemon=True),threading.Thread(target=self.messages,args=(proc,),daemon=True)]
                for t in self.reader_threads: t.start()
        return cfg

    def _stop(self):
        if self.recorder:
            try: self.record(False)
            except RuntimeError as exc:
                with self.lock: self.status['error']=str(exc)
        with self.lock: proc=self.proc
        if proc and proc.poll() is None:
            try:
                proc.stdin.write(b'stop\n');proc.stdin.flush()
                proc.wait(timeout=5)
            except (OSError,subprocess.TimeoutExpired):
                proc.terminate()
                try: proc.wait(timeout=3)
                except subprocess.TimeoutExpired: proc.kill();proc.wait()
        for t in self.reader_threads: t.join(timeout=2)
        if proc:
            for pipe in (proc.stdin,proc.stdout,proc.stderr):
                if pipe: pipe.close()
        with self.lock:
            self.proc=None;self.jpg=b'';self.frame_time=0;self.status.update(running=False,locked=False)
            self.condition.notify_all()

    def stop(self):
        self.scan_stop.set()
        with self.operations: self._stop()

    def command(self, text):
        with self.lock:
            if not self.proc or self.proc.poll() is not None:
                raise ValueError('수신을 먼저 시작하세요.')
            self.proc.stdin.write((text+'\n').encode());self.proc.stdin.flush()

    def tune(self, mhz, scanning=False):
        mhz=int(mhz)
        if not 5362<=mhz<=5945: raise ValueError('5362~5945 MHz 범위만 가능합니다.')
        if not scanning: self.scan_stop.set()
        with self.operations:
            with self.lock:
                if self.config['mode']=='demo': raise ValueError('테스트 영상에서는 채널을 변경할 수 없습니다.')
                self.status.update(locked=False,lock=0,command_error='')
                self.jpg=b'';self.frame_time=0
            self.command(f'tune {mhz*1000000}')
            with self.lock: self.config['frequency']=mhz

    def record(self, enabled):
        with self.operations:
            with self.lock:
                if enabled:
                    if self.recorder: return self.recorder.path.name
                    if not self.proc or self.proc.poll() is not None: raise ValueError('수신을 먼저 시작하세요.')
                    self.recorder=Recorder(ROOT/'recordings',self.config['mode']=='demo')
                    return self.recorder.path.name
                rec=self.recorder; self.recorder=None
            return rec.close() if rec else None

    @staticmethod
    def read_exact(pipe, n):
        result=bytearray()
        while len(result)<n:
            chunk=pipe.read(n-len(result))
            if not chunk: return None
            result.extend(chunk)
        return bytes(result)

    def frames(self, proc):
        while True:
            header=self.read_exact(proc.stdout,8)
            if not header: break
            if header[:4]!=b'JPG1': break
            n=struct.unpack('<I',header[4:])[0]
            if not 4<=n<=16*1024*1024: break
            jpg=self.read_exact(proc.stdout,n)
            if jpg is None: break
            with self.condition:
                if self.proc is not proc: break
                self.jpg=jpg;self.sequence+=1;self.frame_time=time.monotonic();self.frame_history.append(self.frame_time)
                if self.recorder:self.recorder.push(jpg)
                self.condition.notify_all()
        with self.lock:
            if self.proc is proc:
                self.status.update(running=False,locked=False)
                code=proc.poll()
                if code and not self.status.get('error'):self.status['error']=f'수신 프로세스 종료 ({code}). USB 연결과 전원을 확인하세요.'

    def messages(self, proc):
        for raw in iter(proc.stderr.readline,b''):
            line=raw.decode(errors='replace').strip()
            with self.lock:
                if self.proc is not proc: break
                try:
                    obj=json.loads(line)
                    self.status.update(obj);self.telemetry_time=time.monotonic()
                except ValueError:
                    if line:self.logs.append(line[-500:])
            with (ROOT/'logs/receiver.log').open('a') as f: f.write(line+'\n')

    def start_scan(self, band):
        if band not in BANDS and band!='ALL':raise ValueError('알 수 없는 밴드입니다.')
        with self.operations:
            with self.lock:
                if self.scan['active']:raise ValueError('이미 스캔 중입니다.')
                if not self.proc or self.proc.poll() is not None or self.config['mode']=='demo':raise ValueError('실제 장치 수신을 먼저 시작하세요.')
                if self.recorder:raise ValueError('스캔 전 녹화를 종료하세요.')
                self.scan_stop.clear()
                self.scan={'active':True,'results':[],'index':0,'total':0}
            threading.Thread(target=self.scan_channels,args=(band,),daemon=True).start()

    def scan_channels(self, band):
        channels=[]
        for key in BANDS if band=='ALL' else [band]:
            for i,f in enumerate(BANDS[key]):
                if all(x[1]!=f for x in channels):channels.append((key+str(i+1),f))
        with self.lock:
            self.scan['total']=len(channels);original=self.config['frequency']
        best=None
        try:
            for i,(label,mhz) in enumerate(channels):
                if self.scan_stop.is_set():break
                with self.lock:self.scan.update(index=i+1,current=label)
                self.tune(mhz,scanning=True)
                # Allow hardware settling and two fresh telemetry reports, not just RF power.
                if self.scan_stop.wait(1.8):break
                s=self.snapshot()
                item={'channel':label,'frequency':mhz,'lock':s.get('lock',0),'dbfs':s.get('dbfs',-120),'video':s['video_live'] and s.get('frequency')==mhz*1000000}
                with self.lock:self.scan['results'].append(item)
                if item['video'] and (best is None or item['lock']>best['lock']):best=item
            if not self.scan_stop.is_set():self.tune(best['frequency'] if best else original,scanning=True)
        except (ValueError,OSError) as exc:
            with self.lock:self.status['error']=str(exc)
        finally:
            with self.lock:self.scan.update(active=False,found=best)


class Handler(BaseHTTPRequestHandler):
    server_version='AX1672/0.1'
    def log_message(self, fmt, *args):
        # Pairing credentials in URLs must not enter access logs.
        pass
    def send(self, code, body, kind='application/json', headers=None):
        if isinstance(body,(dict,list)):body=json.dumps(body,ensure_ascii=False).encode()
        if isinstance(body,str):body=body.encode()
        self.send_response(code);self.send_header('Content-Type',kind);self.send_header('Content-Length',str(len(body)))
        self.send_header('Cache-Control','no-store');self.send_header('X-Content-Type-Options','nosniff')
        self.send_header('Referrer-Policy','no-referrer');self.send_header('X-Frame-Options','DENY')
        for k,v in (headers or {}).items():self.send_header(k,v)
        self.end_headers();self.wfile.write(body)
    def authorized(self):
        cookie=http.cookies.SimpleCookie()
        try:cookie.load(self.headers.get('Cookie',''))
        except http.cookies.CookieError:return False
        value=cookie.get('vrx_session')
        return bool(value and hmac.compare_digest(value.value,self.server.token))
    def do_GET(self):
        url=urlsplit(self.path);path=url.path
        token=parse_qs(url.query).get('token',[''])[0]
        if path=='/' and token and hmac.compare_digest(token,self.server.token):
            return self.send(303,b'',headers={'Location':'/','Set-Cookie':f'vrx_session={token}; Path=/; HttpOnly; SameSite=Strict'})
        if not self.authorized():return self.send(401,{'error':'노트북의 실행 창 또는 QR 코드에 있는 접속 링크를 사용하세요.'})
        if path=='/api/status':return self.send(200,self.server.service.snapshot())
        if path=='/api/pair':return self.send(200,{'url':self.server.mobile_url})
        if path=='/download/ax1672-vrx-debug.apk':
            apk=ROOT/'artifacts/ax1672-vrx-debug.apk'
            if not apk.is_file():return self.send(404,{'error':'APK를 먼저 빌드하세요.'})
            return self.send(200,apk.read_bytes(),'application/vnd.android.package-archive',{'Content-Disposition':'attachment; filename="ax1672-vrx-debug.apk"'})
        if path=='/pair.svg':return self.send(200,self.server.qr,'image/svg+xml')
        if path=='/stream.mjpg':return self.stream()
        if path=='/snapshot.jpg':
            with self.server.service.lock:jpg=self.server.service.jpg;age=time.monotonic()-self.server.service.frame_time
            if not jpg or age>1.5:return self.send(409,{'error':'현재 수신 영상이 없습니다.'})
            return self.send(200,jpg,'image/jpeg',{'Content-Disposition':'attachment; filename="ax1672.jpg"'})
        if path.startswith('/recordings/'):
            name=path.removeprefix('/recordings/')
            if '/' in name or '\\' in name or not name.endswith('.mp4'):return self.send(404,{'error':'없음'})
            p=ROOT/'recordings'/name
            if not p.is_file():return self.send(404,{'error':'없음'})
            self.send_response(200);self.send_header('Content-Type','video/mp4');self.send_header('Content-Length',str(p.stat().st_size));self.send_header('Content-Disposition',f'attachment; filename="{name}"');self.end_headers()
            with p.open('rb') as f:
                while data:=f.read(262144):self.wfile.write(data)
            return
        static={'/':('index.html','text/html; charset=utf-8'),'/app.js':('app.js','text/javascript'),'/style.css':('style.css','text/css')}
        if path in static:
            name,kind=static[path];return self.send(200,(ROOT/'web'/name).read_bytes(),kind)
        self.send(404,{'error':'없음'})
    def stream(self):
        self.connection.settimeout(1)
        self.connection.setsockopt(socket.IPPROTO_TCP,socket.TCP_NODELAY,1)
        self.connection.setsockopt(socket.SOL_SOCKET,socket.SO_SNDBUF,65536)
        self.send_response(200);self.send_header('Content-Type','multipart/x-mixed-replace; boundary=frame');self.send_header('Cache-Control','no-store');self.end_headers()
        service=self.server.service;seq=-1
        try:
            while True:
                with service.condition:
                    service.condition.wait_for(lambda:service.sequence!=seq and bool(service.jpg),timeout=2)
                    if not service.proc or service.proc.poll() is not None:break
                    if not service.jpg or service.sequence==seq:continue
                    jpg=service.jpg;seq=service.sequence
                self.wfile.write(b'--frame\r\nContent-Type: image/jpeg\r\nContent-Length: '+str(len(jpg)).encode()+b'\r\n\r\n'+jpg+b'\r\n');self.wfile.flush()
        except (OSError,TimeoutError):pass
    def do_POST(self):
        if not self.authorized():return self.send(401,{'error':'인증이 필요합니다.'})
        if self.headers.get('X-VRX-Request')!='1':return self.send(403,{'error':'잘못된 요청입니다.'})
        try:
            length=int(self.headers.get('Content-Length','0'))
            if not 0<length<=4096:raise ValueError('요청 크기 오류')
            data=json.loads(self.rfile.read(length))
            if not isinstance(data,dict):raise ValueError('JSON object required')
            service=self.server.service;path=urlsplit(self.path).path;result=None
            if path=='/api/start':result=service.start(data)
            elif path=='/api/stop':service.stop()
            elif path=='/api/tune':service.tune(data['frequency'])
            elif path=='/api/gain':
                value=int(data['gain'])
                if not 0<=value<=15:raise ValueError('gain 범위 오류')
                service.command(f'gain {value}')
                with service.lock:service.config['gain']=value
            elif path=='/api/scan':service.start_scan(data.get('band','R'))
            elif path=='/api/scan-stop':service.scan_stop.set()
            elif path=='/api/record':result=service.record(bool(data.get('enabled')))
            else:return self.send(404,{'error':'없음'})
            self.send(200,{'ok':True,'result':result})
        except (ValueError,KeyError,TypeError,OSError,RuntimeError,subprocess.TimeoutExpired) as exc:self.send(400,{'error':str(exc)})


def main():
    parser=argparse.ArgumentParser();parser.add_argument('--host',default='0.0.0.0');parser.add_argument('--port',type=int,default=8167);args=parser.parse_args()
    for name in ('artifacts','logs','recordings'): (ROOT/name).mkdir(exist_ok=True)
    token_file=ROOT/'artifacts/session-token'
    if token_file.exists(): token=token_file.read_text().strip()
    else:
        token=secrets.token_urlsafe(24)
        fd=os.open(token_file,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
        with os.fdopen(fd,'w') as f:f.write(token)
    ip='127.0.0.1'
    try:
        with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as s:s.connect(('192.0.2.1',80));ip=s.getsockname()[0]
    except OSError:pass
    server=ThreadingHTTPServer((args.host,args.port),Handler);server.daemon_threads=True
    server.service=ReceiverService();server.token=token
    server.mobile_url=f'http://{ip}:{args.port}/?token={token}'
    import qrcode,qrcode.image.svg
    server.qr=qrcode.make(server.mobile_url,image_factory=qrcode.image.svg.SvgPathImage).to_string()
    (ROOT/'artifacts/mobile-qr.svg').write_bytes(server.qr)
    (ROOT/'artifacts/open-url.txt').write_text(f'http://127.0.0.1:{args.port}/?token={token}\n')
    os.chmod(ROOT/'artifacts/open-url.txt',0o600)
    print(f'노트북: http://127.0.0.1:{args.port}/?token={token}\n모바일 (같은 Wi-Fi): {server.mobile_url}',flush=True)
    def shutdown(*_):threading.Thread(target=server.shutdown,daemon=True).start()
    signal.signal(signal.SIGTERM,shutdown);signal.signal(signal.SIGINT,shutdown)
    try:server.serve_forever()
    finally:server.service.stop();server.server_close()

if __name__=='__main__':main()
