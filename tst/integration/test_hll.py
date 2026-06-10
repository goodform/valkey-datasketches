"""
Integration tests for SKETCH.HLL.* commands.
"""
import os
import time
import pytest
import logging
from datasketches_test_case import DataSketchesTestCase
from valkeytests.valkey_test_case import ReplicationTestCase
from valkeytests.conftest import resource_port_tracker
from valkey import ResponseError

logging.basicConfig(level=logging.DEBUG)


class TestHllCreate(DataSketchesTestCase):

    def test_create_default_lgk(self):
        """SKETCH.HLL.CREATE with default lgK returns OK"""
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.HLL.CREATE', 'mykey')
        assert result == b'OK'

    def test_create_custom_lgk(self):
        """SKETCH.HLL.CREATE with custom lgK returns OK"""
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.HLL.CREATE', 'mykey', '16')
        assert result == b'OK'

    def test_create_duplicate_key(self):
        """SKETCH.HLL.CREATE on existing key returns error"""
        client = self.server.get_new_client()
        client.execute_command('SKETCH.HLL.CREATE', 'mykey')
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.HLL.CREATE', 'mykey')
        assert 'already exists' in str(e.value)

    def test_create_invalid_lgk_low(self):
        """SKETCH.HLL.CREATE with lgK < 4 returns error"""
        client = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.HLL.CREATE', 'mykey', '2')
        assert 'lgK' in str(e.value)

    def test_create_invalid_lgk_high(self):
        """SKETCH.HLL.CREATE with lgK > 21 returns error"""
        client = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.HLL.CREATE', 'mykey', '30')
        assert 'lgK' in str(e.value)

    def test_create_wrong_type(self):
        """SKETCH.HLL.CREATE on a string key returns WRONGTYPE"""
        client = self.server.get_new_client()
        client.set('mykey', 'hello')
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.HLL.CREATE', 'mykey')
        assert 'WRONGTYPE' in str(e.value)


class TestHllAdd(DataSketchesTestCase):

    def test_add_single_item(self):
        """SKETCH.HLL.ADD with a single item returns 1"""
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.HLL.ADD', 'mykey', 'item1')
        assert result == 1

    def test_add_multiple_items(self):
        """SKETCH.HLL.ADD with multiple items returns 1"""
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.HLL.ADD', 'mykey', 'a', 'b', 'c', 'd')
        assert result == 1

    def test_add_to_existing_key(self):
        """SKETCH.HLL.ADD to existing HLL key succeeds"""
        client = self.server.get_new_client()
        client.execute_command('SKETCH.HLL.ADD', 'mykey', 'item1')
        result = client.execute_command('SKETCH.HLL.ADD', 'mykey', 'item2')
        assert result == 1

    def test_add_wrong_type(self):
        """SKETCH.HLL.ADD to a string key returns WRONGTYPE error"""
        client = self.server.get_new_client()
        client.set('mykey', 'hello')
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.HLL.ADD', 'mykey', 'item1')
        assert 'WRONGTYPE' in str(e.value)

    def test_add_no_items(self):
        """SKETCH.HLL.ADD without items returns wrong arity"""
        client = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.HLL.ADD', 'mykey')
        assert 'wrong number of arguments' in str(e.value).lower()


class TestHllMerge(DataSketchesTestCase):

    def test_merge_basic(self):
        """SKETCH.HLL.MERGE merges two keys into dest"""
        client = self.server.get_new_client()
        for i in range(500):
            client.execute_command('SKETCH.HLL.ADD', 'src1', f'item{i}')
        for i in range(500, 1000):
            client.execute_command('SKETCH.HLL.ADD', 'src2', f'item{i}')

        result = client.execute_command('SKETCH.HLL.MERGE', 'dest', '2', 'src1', 'src2')
        assert result == b'OK'

        est = float(client.execute_command('SKETCH.HLL.EST', 'dest'))
        assert est > 800
        assert est < 1200

    def test_merge_wrong_type(self):
        """SKETCH.HLL.MERGE with wrong type key returns error"""
        client = self.server.get_new_client()
        client.set('strkey', 'hello')
        client.execute_command('SKETCH.HLL.ADD', 'hllkey', 'item1')
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.HLL.MERGE', 'dest', '2', 'hllkey', 'strkey')
        assert 'WRONGTYPE' in str(e.value)

    def test_merge_invalid_numkeys(self):
        """SKETCH.HLL.MERGE with wrong numkeys returns error"""
        client = self.server.get_new_client()
        client.execute_command('SKETCH.HLL.ADD', 'src1', 'item1')
        with pytest.raises(ResponseError):
            client.execute_command('SKETCH.HLL.MERGE', 'dest', '3', 'src1')


class TestHllEst(DataSketchesTestCase):

    def test_est_nonexistent_key(self):
        """SKETCH.HLL.EST on nonexistent key returns '0.00'"""
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.HLL.EST', 'nokey')
        assert result == b'0.00'

    def test_est_after_adds(self):
        """SKETCH.HLL.EST returns reasonable float string estimate"""
        client = self.server.get_new_client()
        for i in range(1000):
            client.execute_command('SKETCH.HLL.ADD', 'mykey', f'item{i}')
        result = client.execute_command('SKETCH.HLL.EST', 'mykey')
        estimate = float(result)
        assert estimate > 800
        assert estimate < 1200

    def test_est_empty_sketch(self):
        """SKETCH.HLL.EST on empty created sketch returns '0.00'"""
        client = self.server.get_new_client()
        client.execute_command('SKETCH.HLL.CREATE', 'mykey')
        result = client.execute_command('SKETCH.HLL.EST', 'mykey')
        assert result == b'0.00'

    def test_est_wrong_type(self):
        """SKETCH.HLL.EST on string key returns WRONGTYPE"""
        client = self.server.get_new_client()
        client.set('mykey', 'hello')
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.HLL.EST', 'mykey')
        assert 'WRONGTYPE' in str(e.value)


class TestHllGetraw(DataSketchesTestCase):

    def test_getraw_nonexistent_key(self):
        """SKETCH.HLL.GETRAW on nonexistent key returns None"""
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.HLL.GETRAW', 'nokey')
        assert result is None

    def test_getraw_returns_bytes(self):
        """SKETCH.HLL.GETRAW returns binary data"""
        client = self.server.get_new_client()
        client.execute_command('SKETCH.HLL.ADD', 'mykey', 'item1', 'item2')
        result = client.execute_command('SKETCH.HLL.GETRAW', 'mykey')
        assert isinstance(result, bytes)
        assert len(result) > 0

    def test_getraw_wrong_type(self):
        """SKETCH.HLL.GETRAW on string key returns WRONGTYPE"""
        client = self.server.get_new_client()
        client.set('mykey', 'hello')
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.HLL.GETRAW', 'mykey')
        assert 'WRONGTYPE' in str(e.value)


class TestHllSetraw(DataSketchesTestCase):

    def test_setraw_roundtrip(self):
        """SKETCH.HLL.SETRAW restores a sketch from GETRAW data"""
        client = self.server.get_new_client()
        for i in range(500):
            client.execute_command('SKETCH.HLL.ADD', 'src', f'item{i}')
        raw = client.execute_command('SKETCH.HLL.GETRAW', 'src')

        result = client.execute_command('SKETCH.HLL.SETRAW', 'dst', raw)
        assert result == b'OK'

        src_est = float(client.execute_command('SKETCH.HLL.EST', 'src'))
        dst_est = float(client.execute_command('SKETCH.HLL.EST', 'dst'))
        assert abs(src_est - dst_est) < 0.01

    def test_setraw_invalid_data(self):
        """SKETCH.HLL.SETRAW with invalid blob returns error"""
        client = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.HLL.SETRAW', 'mykey', b'invalid_data')
        assert 'invalid' in str(e.value).lower() or 'ERR' in str(e.value)

    def test_setraw_wrong_type(self):
        """SKETCH.HLL.SETRAW on string key returns WRONGTYPE"""
        client = self.server.get_new_client()
        client.set('mykey', 'hello')
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.HLL.SETRAW', 'mykey', b'\x00\x01')
        assert 'WRONGTYPE' in str(e.value)


class TestHllInfo(DataSketchesTestCase):

    def test_info_returns_array(self):
        """SKETCH.HLL.INFO returns RESP array with metadata"""
        client = self.server.get_new_client()
        client.execute_command('SKETCH.HLL.ADD', 'mykey', 'item1')
        result = client.execute_command('SKETCH.HLL.INFO', 'mykey')
        info = dict(zip(result[0::2], result[1::2]))
        assert info[b'algorithm'] == b'hll'
        assert info[b'lg_k'] == 11
        assert info[b'num_registers'] == 2048
        assert info[b'is_empty'] == 0

    def test_info_custom_lgk(self):
        """SKETCH.HLL.INFO reflects custom lgK and register count"""
        client = self.server.get_new_client()
        client.execute_command('SKETCH.HLL.CREATE', 'mykey', '12')
        result = client.execute_command('SKETCH.HLL.INFO', 'mykey')
        info = dict(zip(result[0::2], result[1::2]))
        assert info[b'lg_k'] == 12
        assert info[b'num_registers'] == 4096

    def test_info_empty_sketch(self):
        """SKETCH.HLL.INFO on empty sketch shows is_empty=1"""
        client = self.server.get_new_client()
        client.execute_command('SKETCH.HLL.CREATE', 'mykey')
        result = client.execute_command('SKETCH.HLL.INFO', 'mykey')
        info = dict(zip(result[0::2], result[1::2]))
        assert info[b'is_empty'] == 1

    def test_info_nonexistent_key(self):
        """SKETCH.HLL.INFO on nonexistent key returns error"""
        client = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.HLL.INFO', 'nokey')
        assert 'no such key' in str(e.value).lower()

    def test_info_wrong_type(self):
        """SKETCH.HLL.INFO on string key returns WRONGTYPE"""
        client = self.server.get_new_client()
        client.set('mykey', 'hello')
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.HLL.INFO', 'mykey')
        assert 'WRONGTYPE' in str(e.value)


class TestHllSketchInfo(DataSketchesTestCase):

    def test_sketch_info_includes_hll(self):
        """SKETCH.INFO should list hll in algorithms"""
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.INFO')
        assert result[4] == b'algorithms'
        assert b'hll' in result[5]


class TestHllReplication(ReplicationTestCase):
    """Tests for HLL command propagation and full sync to replicas."""

    @pytest.fixture(autouse=True)
    def setup_test(self, setup):
        server_path = f"{os.path.dirname(os.path.realpath(__file__))}/.build/binaries/{os.environ['SERVER_VERSION']}/valkey-server"
        self.args = {'loadmodule': os.getenv('MODULE_PATH')}
        self.server, self.client = self.create_server(
            testdir=self.testdir, server_path=server_path, args=self.args)
        self.setup_replication()

    def test_add_propagates_to_replica(self):
        """SKETCH.HLL.ADD on master propagates to replica via command replication"""
        master_client = self.server.get_new_client()
        for i in range(100):
            master_client.execute_command('SKETCH.HLL.ADD', 'mykey', f'item{i}')

        time.sleep(1)

        replica_client = self.replicas[0].get_new_client()
        est = float(replica_client.execute_command('SKETCH.HLL.EST', 'mykey'))
        assert est > 50
        assert est < 200

    def test_merge_propagates_to_replica(self):
        """SKETCH.HLL.MERGE on master propagates to replica"""
        master_client = self.server.get_new_client()
        for i in range(200):
            master_client.execute_command('SKETCH.HLL.ADD', 'src1', f'a{i}')
        for i in range(200):
            master_client.execute_command('SKETCH.HLL.ADD', 'src2', f'b{i}')

        master_client.execute_command('SKETCH.HLL.MERGE', 'dest', '2', 'src1', 'src2')

        time.sleep(1)

        replica_client = self.replicas[0].get_new_client()
        est = float(replica_client.execute_command('SKETCH.HLL.EST', 'dest'))
        assert est > 200
        assert est < 800

    def test_full_sync_rdb(self):
        """HLL data survives full sync (RDB transfer) to a new replica"""
        master_client = self.server.get_new_client()
        for i in range(500):
            master_client.execute_command('SKETCH.HLL.ADD', 'persist_key', f'item{i}')

        master_est = float(master_client.execute_command('SKETCH.HLL.EST', 'persist_key'))

        time.sleep(1)

        replica_client = self.replicas[0].get_new_client()
        replica_est = float(replica_client.execute_command('SKETCH.HLL.EST', 'persist_key'))

        assert abs(master_est - replica_est) < 0.01
