from pathlib import Path
from playwright.sync_api import sync_playwright
import json,time
root=Path(__file__).resolve().parents[1]
url='http://127.0.0.1:8167/?token='+(root/'artifacts/session-token').read_text().strip()
with sync_playwright() as p:
 browser=p.chromium.launch(headless=True)
 page=browser.new_page(viewport={'width':1440,'height':1100})
 errors=[];page.on('pageerror',lambda e:errors.append(str(e)))
 page.goto(url);page.wait_for_selector('#device.ok')
 page.select_option('#mode','demo');page.select_option('#fps','120');page.click('#start')
 page.wait_for_function("!document.getElementById('video').hidden",timeout=15000)
 page.wait_for_function("document.getElementById('videoCanvas').width > 300 && !document.getElementById('videoCanvas').hidden")
 page.wait_for_timeout(1500)
 assert '/ 120 Hz' in page.locator('#frameStats').inner_text()
 assert page.evaluate("Array.from(document.getElementById('videoCanvas').getContext('2d').getImageData(0,0,720,400).data).some((x,i)=>i%4!==3&&x>30)")
 page.screenshot(path=str(root/'artifacts/desktop-demo.png'),full_page=True)
 assert page.locator('#source').inner_text().startswith('SYNTHETIC')
 page.click('#pair');page.wait_for_selector('#pairDialog[open]');page.click('#pairClose')
 page.click('#record');page.wait_for_function("document.getElementById('record').classList.contains('recording')")
 page.wait_for_timeout(2000);page.click('#record');page.wait_for_function("!document.getElementById('record').classList.contains('recording')",timeout=20000)
 mobile=browser.new_page(viewport={'width':390,'height':844},is_mobile=True,has_touch=True,device_scale_factor=1)
 mobile.goto(url);mobile.wait_for_function("!document.getElementById('video').hidden",timeout=10000)
 assert mobile.evaluate('document.documentElement.scrollWidth <= innerWidth'), 'mobile horizontal overflow'
 mobile.screenshot(path=str(root/'artifacts/mobile-demo.png'),full_page=True)
 mobile.close()
 page.click('#stop');page.wait_for_selector('#start:visible')
 page.select_option('#mode','analog');page.select_option('#rate','20')
 page.screenshot(path=str(root/'artifacts/desktop-ready.png'),full_page=True)
 browser.close()
 assert not errors,errors
print(json.dumps({'browser':'Chromium','desktop':'1440x1100','mobile':'390x844','demo_video':True,'recording':True,'js_errors':errors}))
