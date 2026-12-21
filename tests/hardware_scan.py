"""Opt-in: uses the attached AX1672 and scans receive-only. Leaves receiver stopped."""
import http.cookiejar,json,time,urllib.request
from pathlib import Path
root=Path(__file__).resolve().parents[1];url='http://127.0.0.1:8167'
op=urllib.request.build_opener(urllib.request.HTTPCookieProcessor(http.cookiejar.CookieJar()))
op.open(url+'/?token='+(root/'artifacts/session-token').read_text().strip()).read()
def post(path,obj={}):
 return json.load(op.open(urllib.request.Request(url+'/api/'+path,json.dumps(obj).encode(),{'Content-Type':'application/json','X-VRX-Request':'1'}),timeout=20))
def status():return json.load(op.open(url+'/api/status',timeout=5))
try:
 post('start',{'mode':'analog','frequency':5800,'rate':20,'gain':11,'chain':0})
 time.sleep(12);s=status()
 assert s['running'] and s['samples']>100000000 and not s['error'],s
 print('initial',json.dumps({k:s.get(k) for k in ('msps','samples','drops','recoveries','frames','locked','error')}),flush=True)
 post('scan',{'band':'ALL'})
 deadline=time.monotonic()+150
 while time.monotonic()<deadline:
  time.sleep(2);s=status()
  if not s['scan']['active']:break
 assert not s['scan']['active'],'scan timeout'
 assert s['running'] and not s['error'] and not s.get('command_error'),s
 (root/'artifacts/hardware-scan.json').write_text(json.dumps(s,ensure_ascii=False,indent=2))
 print('scan',json.dumps({'channels':len(s['scan']['results']),'found':s['scan']['found'],'samples':s['samples'],'msps':s['msps'],'drops':s['drops'],'recoveries':s['recoveries']}),flush=True)
finally:post('stop')
