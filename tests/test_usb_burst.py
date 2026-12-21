import importlib.util
from pathlib import Path
import unittest
spec=importlib.util.spec_from_file_location('burst',Path(__file__).resolve().parents[1]/'scripts/setup-pi5-burst.py')
burst=importlib.util.module_from_spec(spec);spec.loader.exec_module(burst)
class BurstGuardTests(unittest.TestCase):
 def descriptor(self):
  d=bytearray(135)
  d[:27]=bytes.fromhex('09028700010105a0140904000009ffffff01070584020004000630')
  return bytes(d)
 def test_changes_only_burst_byte(self):
  d=self.descriptor();self.assertEqual(burst.patch_word(d,d+b'\0',15),d[24:27]+b'\x0f')
 def test_restores_default(self):
  d=bytearray(self.descriptor());d[27]=15;d=bytes(d)
  self.assertEqual(burst.patch_word(d,d,0),d[24:27]+b'\0')
 def test_wrong_ram_rejected(self):
  d=self.descriptor()
  with self.assertRaises(RuntimeError):burst.patch_word(d,d[:-1]+b'\1',15)
 def test_other_endpoint_rejected(self):
  d=bytearray(self.descriptor());d[20]=0x85;d=bytes(d)
  with self.assertRaises(RuntimeError):burst.patch_word(d,d,15)
 def test_unsupported_target_rejected(self):
  d=self.descriptor()
  with self.assertRaises(ValueError):burst.patch_word(d,d,16)
if __name__=='__main__':unittest.main()
