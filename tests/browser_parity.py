"""Isolated synthetic browser/recording test: never changes the live server or USB."""
from pathlib import Path
import sys,threading,json,time
from http.server import ThreadingHTTPServer
root=Path(__file__).resolve().parents[1];sys.path.insert(0,str(root))
from server import Handler,ReceiverService
from playwright.sync_api import sync_playwright
server=ThreadingHTTPServer(('127.0.0.1',0),Handler);server.daemon_threads=True
server.token='isolated-browser-test';server.service=ReceiverService();server.mobile_url=f'http://127.0.0.1:{server.server_port}/?token={server.token}';server.qr=b'<svg xmlns="http://www.w3.org/2000/svg"/>'
thread=threading.Thread(target=server.serve_forever,daemon=True);thread.start()
errors=[]
try:
 with sync_playwright() as p:
  browser=p.chromium.launch(headless=True)
  page=browser.new_page(viewport={'width':1440,'height':1100});page.on('pageerror',lambda e:errors.append(str(e)))
  page.goto(server.mobile_url);page.wait_for_selector('#start:visible');page.uncheck('#direct_video');page.select_option('#mode','demo');page.select_option('#fps','120');page.check('#gain_follow');page.click('#start')
  page.wait_for_function("!document.getElementById('videoCanvas').hidden && document.getElementById('videoCanvas').width > 300",timeout=20000)
  page.wait_for_timeout(1700);assert '/ 120 Hz' in page.locator('#frameStats').inner_text()
  assert page.evaluate("Array.from(document.getElementById('videoCanvas').getContext('2d').getImageData(0,0,720,400).data).some((v,i)=>i%4!==3&&v>30)")
  assert 'SYNTHETIC' in page.locator('#source').inner_text()
  assert server.service.config['gain_follow'] is True
  assert '--gain-follow' in server.service.proc.args
  assert page.locator('#gain_follow').is_checked() and page.locator('#gain_follow').is_disabled()
  page.click('#record');page.wait_for_function("document.getElementById('record').classList.contains('recording')")
  name=server.service.snapshot()['recording'];page.wait_for_timeout(2200);page.click('#record');page.wait_for_function("!document.getElementById('record').classList.contains('recording')",timeout=20000)
  assert (root/'recordings'/name).stat().st_size>1000
  mobile=browser.new_page(viewport={'width':390,'height':844},is_mobile=True,has_touch=True);mobile.on('pageerror',lambda e:errors.append(str(e)));mobile.goto(server.mobile_url);mobile.wait_for_function("!document.getElementById('video').hidden && !document.getElementById('video').classList.contains('frame-source') && document.getElementById('video').naturalWidth > 300",timeout=15000)
  assert mobile.locator('#videoCanvas').is_hidden()
  assert mobile.evaluate('document.documentElement.scrollWidth <= innerWidth')
  page.screenshot(path=str(root/'artifacts/mobile-tests/parity-desktop.png'),full_page=True);mobile.screenshot(path=str(root/'artifacts/mobile-tests/parity-browser.png'),full_page=True)
  mobile.close();page.click('#stop');page.wait_for_selector('#start:visible');browser.close()
 assert not errors,errors
 print(json.dumps({'synthetic_video':True,'output_120_option':True,'recording_saved':name,'mobile_layout':True,'js_errors':errors}))
finally:
 server.service.stop();server.shutdown();server.server_close();thread.join()
