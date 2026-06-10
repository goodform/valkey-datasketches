"""Integration tests for SKETCH.ITEMSKETCH.* commands."""
import pytest
import logging
from datasketches_test_case import DataSketchesTestCase
from valkeytests.conftest import resource_port_tracker
from valkey import ResponseError
from valkeytests.valkey_test_case import ReplicationTestCase

logging.basicConfig(level=logging.DEBUG)


class TestItemsketchCreate(DataSketchesTestCase):

    def test_create_default(self):
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.ITEMSKETCH.CREATE', 'mykey')
        assert result == b'OK'

    def test_create_custom_max_map_size(self):
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.ITEMSKETCH.CREATE', 'mykey', '128')
        assert result == b'OK'
        info = client.execute_command('SKETCH.ITEMSKETCH.INFO', 'mykey')
        info_dict = dict(zip(info[0::2], info[1::2]))
        assert info_dict[b'max_map_size'] == 128

    def test_create_already_exists(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.ITEMSKETCH.CREATE', 'mykey')
        with pytest.raises(ResponseError, match="key already exists"):
            client.execute_command('SKETCH.ITEMSKETCH.CREATE', 'mykey')

    def test_create_invalid_max_map_size(self):
        client = self.server.get_new_client()
        with pytest.raises(ResponseError, match="maxMapSize"):
            client.execute_command('SKETCH.ITEMSKETCH.CREATE', 'mykey', '2')

    def test_create_max_map_size_too_large(self):
        client = self.server.get_new_client()
        with pytest.raises(ResponseError, match="maxMapSize"):
            client.execute_command('SKETCH.ITEMSKETCH.CREATE', 'mykey', '999999')


class TestItemsketchAdd(DataSketchesTestCase):

    def test_add_creates_key(self):
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.ITEMSKETCH.ADD', 'mykey', 'apple', 'banana', 'cherry')
        assert result == 1

    def test_add_to_existing(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.ITEMSKETCH.CREATE', 'mykey')
        result = client.execute_command('SKETCH.ITEMSKETCH.ADD', 'mykey', 'foo')
        assert result == 1

    def test_add_binary_key(self):
        client = self.server.get_new_client()
        binary_key = b'\x00\x01\x02\xff'
        result = client.execute_command('SKETCH.ITEMSKETCH.ADD', 'mykey', binary_key)
        assert result == 1
        freq = client.execute_command('SKETCH.ITEMSKETCH.FREQ', 'mykey', binary_key)
        assert freq[0] == 1


class TestItemsketchTopk(DataSketchesTestCase):

    def test_topk_empty_key(self):
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.ITEMSKETCH.TOPK', 'nonexistent', '5')
        assert result == []

    def test_topk_basic(self):
        client = self.server.get_new_client()
        for _ in range(10):
            client.execute_command('SKETCH.ITEMSKETCH.ADD', 'mykey', 'hot')
        for _ in range(5):
            client.execute_command('SKETCH.ITEMSKETCH.ADD', 'mykey', 'warm')
        for _ in range(1):
            client.execute_command('SKETCH.ITEMSKETCH.ADD', 'mykey', 'cold')

        result = client.execute_command('SKETCH.ITEMSKETCH.TOPK', 'mykey', '2')
        # [item1, est1, lb1, ub1, item2, est2, lb2, ub2]
        assert len(result) == 8
        assert result[0] == b'hot'
        assert result[1] == 10

    def test_topk_invalid_k(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.ITEMSKETCH.CREATE', 'mykey')
        with pytest.raises(ResponseError, match="positive integer"):
            client.execute_command('SKETCH.ITEMSKETCH.TOPK', 'mykey', '0')


class TestItemsketchFreq(DataSketchesTestCase):

    def test_freq_empty_key(self):
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.ITEMSKETCH.FREQ', 'nonexistent', 'foo')
        assert result == [0, 0, 0]

    def test_freq_existing_item(self):
        client = self.server.get_new_client()
        for _ in range(7):
            client.execute_command('SKETCH.ITEMSKETCH.ADD', 'mykey', 'hello')
        result = client.execute_command('SKETCH.ITEMSKETCH.FREQ', 'mykey', 'hello')
        assert len(result) == 3
        assert result[0] == 7
        assert result[1] == 7
        assert result[2] >= 7

    def test_freq_nonexistent_item(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.ITEMSKETCH.ADD', 'mykey', 'a')
        result = client.execute_command('SKETCH.ITEMSKETCH.FREQ', 'mykey', 'missing')
        assert len(result) == 3
        assert result[0] == 0


class TestItemsketchMerge(DataSketchesTestCase):

    def test_merge_basic(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.ITEMSKETCH.ADD', 'src1', 'a', 'a', 'a')
        client.execute_command('SKETCH.ITEMSKETCH.ADD', 'src2', 'a', 'b', 'b')
        result = client.execute_command('SKETCH.ITEMSKETCH.MERGE', 'dest', 'src1', 'src2')
        assert result == b'OK'

        freq_a = client.execute_command('SKETCH.ITEMSKETCH.FREQ', 'dest', 'a')
        assert freq_a[0] == 4

        freq_b = client.execute_command('SKETCH.ITEMSKETCH.FREQ', 'dest', 'b')
        assert freq_b[0] == 2

    def test_merge_nonexistent_source_ignored(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.ITEMSKETCH.ADD', 'src1', 'x')
        result = client.execute_command('SKETCH.ITEMSKETCH.MERGE', 'dest', 'src1', 'nonexistent')
        assert result == b'OK'


class TestItemsketchGetrawSetraw(DataSketchesTestCase):

    def test_getraw_nonexistent(self):
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.ITEMSKETCH.GETRAW', 'nonexistent')
        assert result is None

    def test_getraw_setraw_roundtrip(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.ITEMSKETCH.ADD', 'src', 'foo', 'foo', 'bar')
        raw = client.execute_command('SKETCH.ITEMSKETCH.GETRAW', 'src')
        assert raw is not None

        client.execute_command('SKETCH.ITEMSKETCH.SETRAW', 'dst', raw)
        freq_foo = client.execute_command('SKETCH.ITEMSKETCH.FREQ', 'dst', 'foo')
        assert freq_foo[0] == 2
        freq_bar = client.execute_command('SKETCH.ITEMSKETCH.FREQ', 'dst', 'bar')
        assert freq_bar[0] == 1

    def test_setraw_invalid_data(self):
        client = self.server.get_new_client()
        with pytest.raises(ResponseError, match="invalid"):
            client.execute_command('SKETCH.ITEMSKETCH.SETRAW', 'mykey', b'garbage')


class TestItemsketchInfo(DataSketchesTestCase):

    def test_info_basic(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.ITEMSKETCH.CREATE', 'mykey', '32')
        client.execute_command('SKETCH.ITEMSKETCH.ADD', 'mykey', 'a', 'b', 'c')
        info = client.execute_command('SKETCH.ITEMSKETCH.INFO', 'mykey')
        info_dict = dict(zip(info[0::2], info[1::2]))
        assert info_dict[b'algorithm'] == b'itemsketch'
        assert info_dict[b'max_map_size'] == 32
        assert info_dict[b'total_weight'] == 3
        assert info_dict[b'num_entries'] == 3
        assert info_dict[b'is_empty'] == 0

    def test_info_nonexistent(self):
        client = self.server.get_new_client()
        with pytest.raises(ResponseError, match="no such key"):
            client.execute_command('SKETCH.ITEMSKETCH.INFO', 'nonexistent')


class TestItemsketchReplication(ReplicationTestCase):

    @pytest.fixture(autouse=True)
    def setup_test(self, setup):
        import os
        server_path = f"{os.path.dirname(os.path.realpath(__file__))}/.build/binaries/{os.environ['SERVER_VERSION']}/valkey-server"
        self.args = {'loadmodule': os.getenv('MODULE_PATH')}
        self.server, self.client = self.create_server(
            testdir=self.testdir, server_path=server_path, args=self.args)
        self.setup_replication()

    def test_add_propagates(self):
        import time
        primary = self.server.get_new_client()
        primary.execute_command('SKETCH.ITEMSKETCH.ADD', 'mykey', 'hot', 'hot', 'cold')

        time.sleep(1)

        replica = self.replicas[0].get_new_client()
        freq = replica.execute_command('SKETCH.ITEMSKETCH.FREQ', 'mykey', 'hot')
        assert freq[0] == 2

    def test_full_sync_rdb(self):
        import time
        primary = self.server.get_new_client()
        primary.execute_command('SKETCH.ITEMSKETCH.CREATE', 'mykey', '16')
        for i in range(20):
            primary.execute_command('SKETCH.ITEMSKETCH.ADD', 'mykey', f'item{i % 5}')

        time.sleep(1)

        replica = self.replicas[0].get_new_client()
        info = replica.execute_command('SKETCH.ITEMSKETCH.INFO', 'mykey')
        info_dict = dict(zip(info[0::2], info[1::2]))
        assert info_dict[b'total_weight'] == 20


class TestSketchInfoIncludesItemsketch(DataSketchesTestCase):

    def test_info_includes_itemsketch(self):
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.INFO')
        info_dict = dict(zip(result[0::2], result[1::2]))
        assert b'itemsketch' in info_dict[b'algorithms']
