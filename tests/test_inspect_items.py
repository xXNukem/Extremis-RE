from pathlib import Path
import struct
import sys
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import inspect_items


class ItemCatalogueTests(unittest.TestCase):
    def fixture(self):
        data = bytearray(200)
        struct.pack_into('<HII',data,0,30,126,200)
        struct.pack_into('<H',data,126+0x12,1)
        struct.pack_into('<3H',data,146,26,1000,2000)
        # One wall cabinet and one Table A record with a misleading family.
        struct.pack_into('<HH4HH4HH4H',data,152,
                         0,2,100,200,100,0,1,0,1,0x3205,0x2064,1,0,0x5004,0,0)
        return data

    def test_wall_and_table_a_remain_distinct(self):
        result = inspect_items.catalogue(self.fixture())
        self.assertEqual(result['table_a_count'],1)
        self.assertEqual(len(result['wall_panels']),1)
        wall = result['wall_panels'][0]
        self.assertEqual((wall['type'],wall['contents'],wall['a'],wall['b']),
                         ('0x3205','0x2064',[1100,2200],[1100,2000]))
        self.assertEqual((wall['kind'],wall['amount']),(2,100))

    def test_last_zone_and_level_limits(self):
        data = self.fixture()
        struct.pack_into('<II', data, 2+29*4, 126, 200)
        self.assertEqual(inspect_items.catalogue(data, 29)['level'], 30)
        for invalid in (-1, 30):
            with self.assertRaises(ValueError):
                inspect_items.catalogue(data, invalid)
        struct.pack_into('<I', data, 6, 166)
        with self.assertRaises(ValueError):
            inspect_items.catalogue(data)

    def test_panel_context_determines_word_meaning(self):
        describe = inspect_items.describe_panel
        self.assertEqual(describe('supply', 0x1708, 'ABCDEF', '')[2:5],
                         ('reserve oxygen', 1, '1800 units = 288000 ticks'))
        self.assertEqual(describe('weapon', 0x1708, 'ABCDEF', '')[2:5],
                         ('weapon', 1, '1800 rounds'))
        self.assertEqual(describe('supply', 0x5005, 'ABCDEF', '')[1:4],
                         ('N005', 'N card', '0x2005'))
        self.assertEqual(describe('security', 0x0510, 'ABCDEF', '')[:2],
                         ('N005', 'security 16'))

    def test_malformed_data_rejected(self):
        for data in (b'',self.fixture()[:170]):
            with self.assertRaises(ValueError):
                inspect_items.catalogue(data)
        data = self.fixture()
        struct.pack_into('<H',data,168,7) # Invalid first vertex index.
        with self.assertRaises(ValueError):
            inspect_items.catalogue(data)


if __name__ == '__main__':
    unittest.main()
