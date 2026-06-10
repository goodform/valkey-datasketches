"""
Integration tests for SKETCH.CPC.* commands.
"""
import time
import pytest
import logging
from datasketches_test_case import DataSketchesTestCase
from valkeytests.valkey_test_case import ReplicationTestCase
from valkeytests.conftest import resource_port_tracker
from valkey import ResponseError

logging.basicConfig(level=logging.DEBUG)


class TestCpcCreate(DataSketchesTestCase):

    def test_create_default_lgk(self):
        """SKETCH.CPC.CREATE with default lgK returns OK"""
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.CPC.CREATE', 'mykey')
        assert result == b'OK'

    def test_create_custom_lgk(self):
        """SKETCH.CPC.CREATE with custom lgK returns OK"""
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.CPC.CREATE', 'mykey', '16')
        assert result == b'OK'

    def test_create_duplicate_key(self):
        """SKETCH.CPC.CREATE on existing key returns error"""
        client = self.server.get_new_client()
        client.execute_command('SKETCH.CPC.CREATE', 'mykey')
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.CPC.CREATE', 'mykey')
        assert 'already exists' in str(e.value)

    def test_create_invalid_lgk_low(self):
        """SKETCH.CPC.CREATE with lgK < 4 returns error"""
        client = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.CPC.CREATE', 'mykey', '2')
        assert 'lgK' in str(e.value)

    def test_create_invalid_lgk_high(self):
        """SKETCH.CPC.CREATE with lgK > 21 returns error"""
        client = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.CPC.CREATE', 'mykey', '30')
        assert 'lgK' in str(e.value)

    def test_create_wrong_type(self):
        """SKETCH.CPC.CREATE on a string key returns WRONGTYPE"""
        client = self.server.get_new_client()
        client.set('mykey', 'hello')
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.CPC.CREATE', 'mykey')
        assert 'WRONGTYPE' in str(e.value)


class TestCpcAdd(DataSketchesTestCase):

    def test_add_single_item(self):
        """SKETCH.CPC.ADD with a single item returns 1"""
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.CPC.ADD', 'mykey', 'item1')
        assert result == 1

    def test_add_multiple_items(self):
        """SKETCH.CPC.ADD with multiple items returns 1"""
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.CPC.ADD', 'mykey', 'a', 'b', 'c', 'd')
        assert result == 1

    def test_add_to_existing_key(self):
        """SKETCH.CPC.ADD to existing CPC key succeeds"""
        client = self.server.get_new_client()
        client.execute_command('SKETCH.CPC.ADD', 'mykey', 'item1')
        result = client.execute_command('SKETCH.CPC.ADD', 'mykey', 'item2')
        assert result == 1

    def test_add_wrong_type(self):
        """SKETCH.CPC.ADD to a string key returns WRONGTYPE error"""
        client = self.server.get_new_client()
        client.set('mykey', 'hello')
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.CPC.ADD', 'mykey', 'item1')
        assert 'WRONGTYPE' in str(e.value)

    def test_add_no_items(self):
        """SKETCH.CPC.ADD without items returns wrong arity"""
        client = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.CPC.ADD', 'mykey')
        assert 'wrong number of arguments' in str(e.value).lower()


class TestCpcMerge(DataSketchesTestCase):

    def test_merge_basic(self):
        """SKETCH.CPC.MERGE merges two keys into dest"""
        client = self.server.get_new_client()
        for i in range(500):
            client.execute_command('SKETCH.CPC.ADD', 'src1', f'item{i}')
        for i in range(500, 1000):
            client.execute_command('SKETCH.CPC.ADD', 'src2', f'item{i}')

        result = client.execute_command('SKETCH.CPC.MERGE', 'dest', '2', 'src1', 'src2')
        assert result == b'OK'

        est = float(client.execute_command('SKETCH.CPC.EST', 'dest'))
        assert est > 500
        assert est < 2000

    def test_merge_wrong_type(self):
        """SKETCH.CPC.MERGE with wrong type key returns error"""
        client = self.server.get_new_client()
        client.set('strkey', 'hello')
        client.execute_command('SKETCH.CPC.ADD', 'cpckey', 'item1')
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.CPC.MERGE', 'dest', '2', 'cpckey', 'strkey')
        assert 'WRONGTYPE' in str(e.value)

    def test_merge_invalid_numkeys(self):
        """SKETCH.CPC.MERGE with wrong numkeys returns error"""
        client = self.server.get_new_client()
        client.execute_command('SKETCH.CPC.ADD', 'src1', 'item1')
        with pytest.raises(ResponseError):
            client.execute_command('SKETCH.CPC.MERGE', 'dest', '3', 'src1')


class TestCpcEst(DataSketchesTestCase):

    def test_est_nonexistent_key(self):
        """SKETCH.CPC.EST on nonexistent key returns '0.00'"""
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.CPC.EST', 'nokey')
        assert result == b'0.00'

    def test_est_after_adds(self):
        """SKETCH.CPC.EST returns reasonable float string estimate"""
        client = self.server.get_new_client()
        for i in range(1000):
            client.execute_command('SKETCH.CPC.ADD', 'mykey', f'item{i}')
        result = client.execute_command('SKETCH.CPC.EST', 'mykey')
        estimate = float(result)
        assert estimate > 500
        assert estimate < 2000

    def test_est_empty_sketch(self):
        """SKETCH.CPC.EST on empty created sketch returns '0.00'"""
        client = self.server.get_new_client()
        client.execute_command('SKETCH.CPC.CREATE', 'mykey')
        result = client.execute_command('SKETCH.CPC.EST', 'mykey')
        assert result == b'0.00'

    def test_est_wrong_type(self):
        """SKETCH.CPC.EST on string key returns WRONGTYPE"""
        client = self.server.get_new_client()
        client.set('mykey', 'hello')
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.CPC.EST', 'mykey')
        assert 'WRONGTYPE' in str(e.value)


class TestCpcGetraw(DataSketchesTestCase):

    def test_getraw_nonexistent_key(self):
        """SKETCH.CPC.GETRAW on nonexistent key returns None"""
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.CPC.GETRAW', 'nokey')
        assert result is None

    def test_getraw_returns_bytes(self):
        """SKETCH.CPC.GETRAW returns binary data"""
        client = self.server.get_new_client()
        client.execute_command('SKETCH.CPC.ADD', 'mykey', 'item1', 'item2')
        result = client.execute_command('SKETCH.CPC.GETRAW', 'mykey')
        assert isinstance(result, bytes)
        assert len(result) > 0

    def test_getraw_wrong_type(self):
        """SKETCH.CPC.GETRAW on string key returns WRONGTYPE"""
        client = self.server.get_new_client()
        client.set('mykey', 'hello')
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.CPC.GETRAW', 'mykey')
        assert 'WRONGTYPE' in str(e.value)


class TestCpcSetraw(DataSketchesTestCase):

    def test_setraw_roundtrip(self):
        """SKETCH.CPC.SETRAW restores a sketch from GETRAW data"""
        client = self.server.get_new_client()
        for i in range(500):
            client.execute_command('SKETCH.CPC.ADD', 'src', f'item{i}')
        raw = client.execute_command('SKETCH.CPC.GETRAW', 'src')

        result = client.execute_command('SKETCH.CPC.SETRAW', 'dst', raw)
        assert result == b'OK'

        src_est = float(client.execute_command('SKETCH.CPC.EST', 'src'))
        dst_est = float(client.execute_command('SKETCH.CPC.EST', 'dst'))
        assert abs(src_est - dst_est) < 0.01

    def test_setraw_invalid_data(self):
        """SKETCH.CPC.SETRAW with invalid blob returns error"""
        client = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.CPC.SETRAW', 'mykey', b'invalid_data')
        assert 'invalid' in str(e.value).lower() or 'ERR' in str(e.value)

    def test_setraw_wrong_type(self):
        """SKETCH.CPC.SETRAW on string key returns WRONGTYPE"""
        client = self.server.get_new_client()
        client.set('mykey', 'hello')
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.CPC.SETRAW', 'mykey', b'\x00\x01')
        assert 'WRONGTYPE' in str(e.value)


class TestCpcInfo(DataSketchesTestCase):

    def test_info_returns_array(self):
        """SKETCH.CPC.INFO returns RESP array with metadata"""
        client = self.server.get_new_client()
        client.execute_command('SKETCH.CPC.ADD', 'mykey', 'item1')
        result = client.execute_command('SKETCH.CPC.INFO', 'mykey')
        # Result is a flat array: [key, val, key, val, ...]
        info = dict(zip(result[0::2], result[1::2]))
        assert info[b'algorithm'] == b'cpc'
        assert info[b'lg_k'] == 11
        assert info[b'num_coupons'] > 0
        assert info[b'is_empty'] == 0

    def test_info_empty_sketch(self):
        """SKETCH.CPC.INFO on empty sketch shows is_empty=1"""
        client = self.server.get_new_client()
        client.execute_command('SKETCH.CPC.CREATE', 'mykey')
        result = client.execute_command('SKETCH.CPC.INFO', 'mykey')
        info = dict(zip(result[0::2], result[1::2]))
        assert info[b'is_empty'] == 1
        assert info[b'num_coupons'] == 0

    def test_info_nonexistent_key(self):
        """SKETCH.CPC.INFO on nonexistent key returns error"""
        client = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.CPC.INFO', 'nokey')
        assert 'no such key' in str(e.value).lower()

    def test_info_wrong_type(self):
        """SKETCH.CPC.INFO on string key returns WRONGTYPE"""
        client = self.server.get_new_client()
        client.set('mykey', 'hello')
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.CPC.INFO', 'mykey')
        assert 'WRONGTYPE' in str(e.value)


class TestSketchInfo(DataSketchesTestCase):

    def test_sketch_info_includes_cpc(self):
        """SKETCH.INFO should list cpc in algorithms"""
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.INFO')
        assert result[4] == b'algorithms'
        assert b'cpc' in result[5]


class TestCpcReplication(ReplicationTestCase):
    """Tests for CPC command propagation and full sync to replicas."""

    @pytest.fixture(autouse=True)
    def setup_test(self, setup):
        import os
        server_path = f"{os.path.dirname(os.path.realpath(__file__))}/.build/binaries/{os.environ['SERVER_VERSION']}/valkey-server"
        self.args = {'loadmodule': os.getenv('MODULE_PATH')}
        self.server, self.client = self.create_server(
            testdir=self.testdir, server_path=server_path, args=self.args)
        self.setup_replication()

    def test_add_propagates_to_replica(self):
        """SKETCH.CPC.ADD on master propagates to replica via command replication"""
        master_client = self.server.get_new_client()
        for i in range(100):
            master_client.execute_command('SKETCH.CPC.ADD', 'mykey', f'item{i}')

        time.sleep(1)

        replica_client = self.replicas[0].get_new_client()
        est = float(replica_client.execute_command('SKETCH.CPC.EST', 'mykey'))
        assert est > 50
        assert est < 200

    def test_merge_propagates_to_replica(self):
        """SKETCH.CPC.MERGE on master propagates to replica"""
        master_client = self.server.get_new_client()
        for i in range(200):
            master_client.execute_command('SKETCH.CPC.ADD', 'src1', f'a{i}')
        for i in range(200):
            master_client.execute_command('SKETCH.CPC.ADD', 'src2', f'b{i}')

        master_client.execute_command('SKETCH.CPC.MERGE', 'dest', '2', 'src1', 'src2')

        time.sleep(1)

        replica_client = self.replicas[0].get_new_client()
        est = float(replica_client.execute_command('SKETCH.CPC.EST', 'dest'))
        assert est > 200
        assert est < 800

    def test_full_sync_rdb(self):
        """CPC data survives full sync (RDB transfer) to a new replica"""
        master_client = self.server.get_new_client()
        for i in range(500):
            master_client.execute_command('SKETCH.CPC.ADD', 'persist_key', f'item{i}')

        master_est = float(master_client.execute_command('SKETCH.CPC.EST', 'persist_key'))

        time.sleep(1)

        replica_client = self.replicas[0].get_new_client()
        replica_est = float(replica_client.execute_command('SKETCH.CPC.EST', 'persist_key'))

        assert abs(master_est - replica_est) < 0.01
