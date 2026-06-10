"""Integration tests for SKETCH.LONGSKETCH.* commands."""
import pytest
import logging
from datasketches_test_case import DataSketchesTestCase
from valkeytests.conftest import resource_port_tracker
from valkey import ResponseError
from valkeytests.valkey_test_case import ReplicationTestCase

logging.basicConfig(level=logging.DEBUG)


class TestLongsketchCreate(DataSketchesTestCase):

    def test_create_default(self):
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.LONGSKETCH.CREATE', 'mykey')
        assert result == b'OK'

    def test_create_custom_max_map_size(self):
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.LONGSKETCH.CREATE', 'mykey', '128')
        assert result == b'OK'
        info = client.execute_command('SKETCH.LONGSKETCH.INFO', 'mykey')
        # info is a flat array: [field, value, ...]
        info_dict = dict(zip(info[0::2], info[1::2]))
        assert info_dict[b'max_map_size'] == 128

    def test_create_already_exists(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.LONGSKETCH.CREATE', 'mykey')
        with pytest.raises(ResponseError, match="key already exists"):
            client.execute_command('SKETCH.LONGSKETCH.CREATE', 'mykey')

    def test_create_invalid_max_map_size(self):
        client = self.server.get_new_client()
        with pytest.raises(ResponseError, match="maxMapSize"):
            client.execute_command('SKETCH.LONGSKETCH.CREATE', 'mykey', '2')

    def test_create_max_map_size_too_large(self):
        client = self.server.get_new_client()
        with pytest.raises(ResponseError, match="maxMapSize"):
            client.execute_command('SKETCH.LONGSKETCH.CREATE', 'mykey', '999999')


class TestLongsketchAdd(DataSketchesTestCase):

    def test_add_creates_key(self):
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.LONGSKETCH.ADD', 'mykey', '1', '2', '3')
        assert result == 1

    def test_add_to_existing(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.LONGSKETCH.CREATE', 'mykey')
        result = client.execute_command('SKETCH.LONGSKETCH.ADD', 'mykey', '42')
        assert result == 1

    def test_add_invalid_value(self):
        client = self.server.get_new_client()
        with pytest.raises(ResponseError, match="integer"):
            client.execute_command('SKETCH.LONGSKETCH.ADD', 'mykey', 'notanumber')

    def test_add_negative_values(self):
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.LONGSKETCH.ADD', 'mykey', '-100', '-200')
        assert result == 1


class TestLongsketchTopk(DataSketchesTestCase):

    def test_topk_empty_key(self):
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.LONGSKETCH.TOPK', 'nonexistent', '5')
        assert result == []

    def test_topk_basic(self):
        client = self.server.get_new_client()
        # Add items with known frequencies
        for _ in range(10):
            client.execute_command('SKETCH.LONGSKETCH.ADD', 'mykey', '1')
        for _ in range(5):
            client.execute_command('SKETCH.LONGSKETCH.ADD', 'mykey', '2')
        for _ in range(1):
            client.execute_command('SKETCH.LONGSKETCH.ADD', 'mykey', '3')

        result = client.execute_command('SKETCH.LONGSKETCH.TOPK', 'mykey', '2')
        # Result is flat: [value, est, lb, ub, value, est, lb, ub, ...]
        assert len(result) == 8  # 2 items * 4 fields each
        # First item should be value 1 with highest estimate
        assert result[0] == 1
        assert result[1] == 10  # estimate

    def test_topk_invalid_k(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.LONGSKETCH.CREATE', 'mykey')
        with pytest.raises(ResponseError, match="positive integer"):
            client.execute_command('SKETCH.LONGSKETCH.TOPK', 'mykey', '0')


class TestLongsketchFreq(DataSketchesTestCase):

    def test_freq_empty_key(self):
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.LONGSKETCH.FREQ', 'nonexistent', '42')
        assert result == [0, 0, 0]

    def test_freq_existing_item(self):
        client = self.server.get_new_client()
        for _ in range(7):
            client.execute_command('SKETCH.LONGSKETCH.ADD', 'mykey', '42')
        result = client.execute_command('SKETCH.LONGSKETCH.FREQ', 'mykey', '42')
        # [estimate, lower_bound, upper_bound]
        assert len(result) == 3
        assert result[0] == 7  # estimate
        assert result[1] == 7  # lower_bound
        assert result[2] >= 7  # upper_bound >= estimate

    def test_freq_nonexistent_item(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.LONGSKETCH.ADD', 'mykey', '1')
        result = client.execute_command('SKETCH.LONGSKETCH.FREQ', 'mykey', '999')
        assert len(result) == 3
        assert result[0] == 0  # estimate for non-tracked item

    def test_freq_invalid_item(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.LONGSKETCH.CREATE', 'mykey')
        with pytest.raises(ResponseError, match="integer"):
            client.execute_command('SKETCH.LONGSKETCH.FREQ', 'mykey', 'abc')


class TestLongsketchMerge(DataSketchesTestCase):

    def test_merge_basic(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.LONGSKETCH.ADD', 'src1', '1', '1', '1')
        client.execute_command('SKETCH.LONGSKETCH.ADD', 'src2', '1', '2', '2')
        result = client.execute_command('SKETCH.LONGSKETCH.MERGE', 'dest', 'src1', 'src2')
        assert result == b'OK'

        freq1 = client.execute_command('SKETCH.LONGSKETCH.FREQ', 'dest', '1')
        assert freq1[0] == 4  # 3 from src1 + 1 from src2

        freq2 = client.execute_command('SKETCH.LONGSKETCH.FREQ', 'dest', '2')
        assert freq2[0] == 2

    def test_merge_nonexistent_source_ignored(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.LONGSKETCH.ADD', 'src1', '5')
        result = client.execute_command('SKETCH.LONGSKETCH.MERGE', 'dest', 'src1', 'nonexistent')
        assert result == b'OK'


class TestLongsketchGetrawSetraw(DataSketchesTestCase):

    def test_getraw_nonexistent(self):
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.LONGSKETCH.GETRAW', 'nonexistent')
        assert result is None

    def test_getraw_setraw_roundtrip(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.LONGSKETCH.ADD', 'src', '10', '10', '20')
        raw = client.execute_command('SKETCH.LONGSKETCH.GETRAW', 'src')
        assert raw is not None

        client.execute_command('SKETCH.LONGSKETCH.SETRAW', 'dst', raw)
        freq10 = client.execute_command('SKETCH.LONGSKETCH.FREQ', 'dst', '10')
        assert freq10[0] == 2
        freq20 = client.execute_command('SKETCH.LONGSKETCH.FREQ', 'dst', '20')
        assert freq20[0] == 1

    def test_setraw_invalid_data(self):
        client = self.server.get_new_client()
        with pytest.raises(ResponseError, match="invalid"):
            client.execute_command('SKETCH.LONGSKETCH.SETRAW', 'mykey', b'garbage')


class TestLongsketchInfo(DataSketchesTestCase):

    def test_info_basic(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.LONGSKETCH.CREATE', 'mykey', '32')
        client.execute_command('SKETCH.LONGSKETCH.ADD', 'mykey', '1', '2', '3')
        info = client.execute_command('SKETCH.LONGSKETCH.INFO', 'mykey')
        info_dict = dict(zip(info[0::2], info[1::2]))
        assert info_dict[b'algorithm'] == b'longsketch'
        assert info_dict[b'max_map_size'] == 32
        assert info_dict[b'total_weight'] == 3
        assert info_dict[b'num_entries'] == 3
        assert info_dict[b'is_empty'] == 0

    def test_info_nonexistent(self):
        client = self.server.get_new_client()
        with pytest.raises(ResponseError, match="no such key"):
            client.execute_command('SKETCH.LONGSKETCH.INFO', 'nonexistent')


class TestLongsketchReplication(ReplicationTestCase):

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
        primary.execute_command('SKETCH.LONGSKETCH.ADD', 'mykey', '42', '42', '7')

        time.sleep(1)

        replica = self.replicas[0].get_new_client()
        freq = replica.execute_command('SKETCH.LONGSKETCH.FREQ', 'mykey', '42')
        assert freq[0] == 2

    def test_full_sync_rdb(self):
        import time
        primary = self.server.get_new_client()
        primary.execute_command('SKETCH.LONGSKETCH.CREATE', 'mykey', '16')
        for i in range(20):
            primary.execute_command('SKETCH.LONGSKETCH.ADD', 'mykey', str(i % 5))

        time.sleep(1)

        replica = self.replicas[0].get_new_client()
        info = replica.execute_command('SKETCH.LONGSKETCH.INFO', 'mykey')
        info_dict = dict(zip(info[0::2], info[1::2]))
        assert info_dict[b'total_weight'] == 20


class TestSketchInfoIncludesLongsketch(DataSketchesTestCase):

    def test_info_includes_longsketch(self):
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.INFO')
        info_dict = dict(zip(result[0::2], result[1::2]))
        assert b'longsketch' in info_dict[b'algorithms']
