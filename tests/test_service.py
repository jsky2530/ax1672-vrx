import http.client,json,threading,unittest,time
from http.server import ThreadingHTTPServer
from unittest.mock import Mock
from server import Handler,ReceiverService

class RequestBoundaryTests(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
  cls.server=ThreadingHTTPServer(('127.0.0.1',0),Handler)
  cls.server.token='test-session-token'
  cls.server.service=Mock()
  cls.server.service.snapshot.return_value={'running':False}
  cls.thread=threading.Thread(target=cls.server.serve_forever);cls.thread.start()
 @classmethod
 def tearDownClass(cls):cls.server.shutdown();cls.server.server_close();cls.thread.join()
 def request(self,method,path,data=None,headers=None):
  conn=http.client.HTTPConnection('127.0.0.1',self.server.server_port,timeout=3)
  conn.request(method,path,data,headers or {});r=conn.getresponse();result=(r.status,r.read(),dict(r.getheaders()));conn.close();return result
 def test_unauthorized_cannot_start_radio(self):
  self.assertEqual(self.request('POST','/api/start','{}',{'X-VRX-Request':'1'})[0],401)
 def test_cross_site_cannot_change_channel(self):
  self.assertEqual(self.request('POST','/api/tune','{"frequency":5800}',{'Cookie':'vrx_session=test-session-token'})[0],403)
 def test_pairing_removes_secret_from_location(self):
  code,_,headers=self.request('GET','/?token=test-session-token')
  self.assertEqual(code,303);self.assertEqual(headers['Location'],'/');self.assertIn('HttpOnly',headers['Set-Cookie'])
 def test_status_requires_session(self):
  self.assertEqual(self.request('GET','/api/status')[0],401)
  self.assertEqual(self.request('GET','/api/status',headers={'Cookie':'vrx_session=test-session-token'})[0],200)
 def test_oversized_body_rejected(self):
  self.assertEqual(self.request('POST','/api/start','x'*4100,{'Cookie':'vrx_session=test-session-token','X-VRX-Request':'1'})[0],400)
 def test_recording_path_traversal_rejected(self):
  self.assertEqual(self.request('GET','/recordings/../../secret.mp4',headers={'Cookie':'vrx_session=test-session-token'})[0],404)
 def test_invalid_configuration_does_not_stop_receiver(self):
  s=ReceiverService();s._stop=Mock()
  with self.assertRaises(ValueError):s.start({'frequency':999999})
  s._stop.assert_not_called()
 def test_hdz_forces_required_sample_rate(self):
  self.assertEqual(ReceiverService.validate({'mode':'hdzero','rate':20})['rate'],40)

class DiversityConfigTests(unittest.TestCase):
 def test_dual_requires_full_rate(self):
  self.assertEqual(ReceiverService.validate({'diversity':3,'rate':20})['rate'],40)
 def test_dual_hdz_full_rate(self):
  self.assertEqual(ReceiverService.validate({'diversity':3,'mode':'hdzero','rate':20})['rate'],40)
 def test_dual_demo_rejected(self):
  with self.assertRaises(ValueError):ReceiverService.validate({'diversity':1,'mode':'demo'})
 def test_120_output_supported(self):
  self.assertEqual(ReceiverService.validate({'fps':120})['fps'],120)

class WeakSignalDisplayTests(unittest.TestCase):
 def test_fresh_unlocked_frame_remains_visible(self):
  s=ReceiverService();s.proc=Mock();s.proc.poll.return_value=None;s.status['locked']=False;s.frame_time=time.monotonic()
  self.assertTrue(s.snapshot()['video_live'])
 def test_stale_frame_is_not_reported_as_live(self):
  s=ReceiverService();s.proc=Mock();s.proc.poll.return_value=None;s.frame_time=time.monotonic()-2
  self.assertFalse(s.snapshot()['video_live'])

if __name__=='__main__':unittest.main()
