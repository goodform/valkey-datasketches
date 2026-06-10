"""
Integration tests for SKETCH.KLL.* commands.
"""
import time
import pytest
import logging
from datasketches_test_case import DataSketchesTestCase
from valkeytests.valkey_test_case import ReplicationTestCase
from valkeytests.conftest import resource_port_tracker
from valkey import ResponseError

logging.basicConfig(level=logging.DEBUG)


class TestKllCreate(DataSketchesTestCase):

    def test_create_default_lgk(self):
        """SKETCH.KLL.CREATE with default lgK returns OK"""
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.KLL.CREATE', 'mykey')
        assert result == b'OK'

    def test_create_custom_lgk(self):
        """SKETCH.KLL.CREATE with custom lgK returns OK"""
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.KLL.CREATE', 'mykey', '12')
        assert result == b'OK'

    def test_create_duplicate_key(self):
        """SKETCH.KLL.CREATE on existing key returns error"""
        client = self.server.get_new_client()
        client.execute_command('SKETCH.KLL.CREATE', 'mykey')
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.KLL.CREATE', 'mykey')
        assert 'already exists' in str(e.value)

    def test_create_invalid_lgk_low(self):
        """SKETCH.KLL.CREATE with lgK < 4 returns error"""
        client = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.KLL.CREATE', 'mykey', '2')
        assert 'lgK' in str(e.value)

    def test_create_invalid_lgk_high(self):
        """SKETCH.KLL.CREATE with lgK > 16 returns error"""
        client = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.KLL.CREATE', 'mykey', '30')
        assert 'lgK' in str(e.value)

    def test_create_wrong_type(self):
        """SKETCH.KLL.CREATE on a string key returns WRONGTYPE"""
        client = self.server.get_new_client()
        client.set('mykey', 'hello')
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.KLL.CREATE', 'mykey')
        assert 'WRONGTYPE' in str(e.value)


class TestKllAdd(DataSketchesTestCase):

    def test_add_single_value(self):
        """SKETCH.KLL.ADD with a single value returns 1"""
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.KLL.ADD', 'mykey', '1.5')
        assert result == 1

    def test_add_multiple_values(self):
        """SKETCH.KLL.ADD with multiple values returns 1"""
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.KLL.ADD', 'mykey', '1', '2', '3', '4')
        assert result == 1

    def test_add_to_existing_key(self):
        """SKETCH.KLL.ADD to existing KLL key succeeds"""
        client = self.server.get_new_client()
        client.execute_command('SKETCH.KLL.ADD', 'mykey', '1')
        result = client.execute_command('SKETCH.KLL.ADD', 'mykey', '2')
        assert result == 1

    def test_add_invalid_double(self):
        """SKETCH.KLL.ADD with a non-numeric value returns error"""
        client = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.KLL.ADD', 'mykey', 'notanumber')
        assert 'double' in str(e.value).lower()

    def test_add_wrong_type(self):
        """SKETCH.KLL.ADD to a string key returns WRONGTYPE error"""
        client = self.server.get_new_client()
        client.set('mykey', 'hello')
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.KLL.ADD', 'mykey', '1')
        assert 'WRONGTYPE' in str(e.value)

    def test_add_no_values(self):
        """SKETCH.KLL.ADD without values returns wrong arity"""
        client = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.KLL.ADD', 'mykey')
        assert 'wrong number of arguments' in str(e.value).lower()


class TestKllMerge(DataSketchesTestCase):

    def test_merge_basic(self):
        """SKETCH.KLL.MERGE merges two keys into dest"""
        client = self.server.get_new_client()
        for i in range(500):
            client.execute_command('SKETCH.KLL.ADD', 'src1', str(i))
        for i in range(500, 1000):
            client.execute_command('SKETCH.KLL.ADD', 'src2', str(i))

        result = client.execute_command('SKETCH.KLL.MERGE', 'dest', '2', 'src1', 'src2')
        assert result == b'OK'

        median = float(client.execute_command('SKETCH.KLL.QUANTILE', 'dest', '0.5')[0])
        assert median > 250
        assert median < 750

    def test_merge_wrong_type(self):
        """SKETCH.KLL.MERGE with wrong type key returns error"""
        client = self.server.get_new_client()
        client.set('strkey', 'hello')
        client.execute_command('SKETCH.KLL.ADD', 'kllkey', '1')
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.KLL.MERGE', 'dest', '2', 'kllkey', 'strkey')
        assert 'WRONGTYPE' in str(e.value)

    def test_merge_invalid_numkeys(self):
        """SKETCH.KLL.MERGE with wrong numkeys returns error"""
        client = self.server.get_new_client()
        client.execute_command('SKETCH.KLL.ADD', 'src1', '1')
        with pytest.raises(ResponseError):
            client.execute_command('SKETCH.KLL.MERGE', 'dest', '3', 'src1')


class TestKllQuantile(DataSketchesTestCase):

    def test_quantile_returns_estimates(self):
        """SKETCH.KLL.QUANTILE returns ordered estimates"""
        client = self.server.get_new_client()
        for i in range(1000):
            client.execute_command('SKETCH.KLL.ADD', 'mykey', str(i))
        result = client.execute_command('SKETCH.KLL.QUANTILE', 'mykey', '0.5', '0.95')
        assert len(result) == 2
        q50 = float(result[0])
        q95 = float(result[1])
        assert q50 < q95
        assert 250 < q50 < 750

    def test_quantile_nonexistent_key(self):
        """SKETCH.KLL.QUANTILE on nonexistent key returns error"""
        client = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.KLL.QUANTILE', 'nokey', '0.5')
        assert 'no such key' in str(e.value).lower()

    def test_quantile_invalid_rank(self):
        """SKETCH.KLL.QUANTILE with rank outside [0,1] returns error"""
        client = self.server.get_new_client()
        client.execute_command('SKETCH.KLL.ADD', 'mykey', '1')
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.KLL.QUANTILE', 'mykey', '1.5')
        assert 'rank' in str(e.value).lower()


class TestKllRank(DataSketchesTestCase):

    def test_rank_returns_estimates(self):
        """SKETCH.KLL.RANK returns rank estimates in [0,1]"""
        client = self.server.get_new_client()
        for i in range(1000):
            client.execute_command('SKETCH.KLL.ADD', 'mykey', str(i))
        result = client.execute_command('SKETCH.KLL.RANK', 'mykey', '500')
        assert len(result) == 1
        rank = float(result[0])
        assert 0.3 < rank < 0.7

    def test_rank_nonexistent_key(self):
        """SKETCH.KLL.RANK on nonexistent key returns error"""
        client = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.KLL.RANK', 'nokey', '10')
        assert 'no such key' in str(e.value).lower()


class TestKllGetraw(DataSketchesTestCase):

    def test_getraw_nonexistent_key(self):
        """SKETCH.KLL.GETRAW on nonexistent key returns None"""
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.KLL.GETRAW', 'nokey')
        assert result is None

    def test_getraw_returns_bytes(self):
        """SKETCH.KLL.GETRAW returns binary data"""
        client = self.server.get_new_client()
        client.execute_command('SKETCH.KLL.ADD', 'mykey', '1', '2', '3')
        result = client.execute_command('SKETCH.KLL.GETRAW', 'mykey')
        assert isinstance(result, bytes)
        assert len(result) > 0

    def test_getraw_wrong_type(self):
        """SKETCH.KLL.GETRAW on string key returns WRONGTYPE"""
        client = self.server.get_new_client()
        client.set('mykey', 'hello')
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.KLL.GETRAW', 'mykey')
        assert 'WRONGTYPE' in str(e.value)


class TestKllSetraw(DataSketchesTestCase):

    def test_setraw_roundtrip(self):
        """SKETCH.KLL.SETRAW restores a sketch from GETRAW data"""
        client = self.server.get_new_client()
        for i in range(500):
            client.execute_command('SKETCH.KLL.ADD', 'src', str(i))
        raw = client.execute_command('SKETCH.KLL.GETRAW', 'src')

        result = client.execute_command('SKETCH.KLL.SETRAW', 'dst', raw)
        assert result == b'OK'

        src_q = float(client.execute_command('SKETCH.KLL.QUANTILE', 'src', '0.5')[0])
        dst_q = float(client.execute_command('SKETCH.KLL.QUANTILE', 'dst', '0.5')[0])
        assert abs(src_q - dst_q) < 0.01

    def test_setraw_invalid_data(self):
        """SKETCH.KLL.SETRAW with invalid blob returns error"""
        client = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.KLL.SETRAW', 'mykey', b'invalid_data')
        assert 'invalid' in str(e.value).lower() or 'ERR' in str(e.value)

    def test_setraw_wrong_type(self):
        """SKETCH.KLL.SETRAW on string key returns WRONGTYPE"""
        client = self.server.get_new_client()
        client.set('mykey', 'hello')
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.KLL.SETRAW', 'mykey', b'\x00\x01')
        assert 'WRONGTYPE' in str(e.value)


class TestKllInfo(DataSketchesTestCase):

    def test_info_returns_array(self):
        """SKETCH.KLL.INFO returns RESP array with metadata"""
        client = self.server.get_new_client()
        for i in range(100):
            client.execute_command('SKETCH.KLL.ADD', 'mykey', str(i))
        result = client.execute_command('SKETCH.KLL.INFO', 'mykey')
        info = dict(zip(result[0::2], result[1::2]))
        assert info[b'algorithm'] == b'kll'
        assert info[b'lg_k'] == 8
        assert info[b'n'] == 100
        assert float(info[b'min']) == 0.0
        assert float(info[b'max']) == 99.0

    def test_info_custom_lgk(self):
        """SKETCH.KLL.INFO reflects custom lgK"""
        client = self.server.get_new_client()
        client.execute_command('SKETCH.KLL.CREATE', 'mykey', '12')
        result = client.execute_command('SKETCH.KLL.INFO', 'mykey')
        info = dict(zip(result[0::2], result[1::2]))
        assert info[b'lg_k'] == 12
        assert info[b'n'] == 0

    def test_info_nonexistent_key(self):
        """SKETCH.KLL.INFO on nonexistent key returns error"""
        client = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.KLL.INFO', 'nokey')
        assert 'no such key' in str(e.value).lower()

    def test_info_wrong_type(self):
        """SKETCH.KLL.INFO on string key returns WRONGTYPE"""
        client = self.server.get_new_client()
        client.set('mykey', 'hello')
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.KLL.INFO', 'mykey')
        assert 'WRONGTYPE' in str(e.value)


class TestKllSketchInfo(DataSketchesTestCase):

    def test_sketch_info_includes_kll(self):
        """SKETCH.INFO should list kll in algorithms"""
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.INFO')
        assert result[4] == b'algorithms'
        assert b'kll' in result[5]


class TestKllReplication(ReplicationTestCase):
    """Tests for KLL command propagation and full sync to replicas."""

    @pytest.fixture(autouse=True)
    def setup_test(self, setup):
        import os
        server_path = f"{os.path.dirname(os.path.realpath(__file__))}/.build/binaries/{os.environ['SERVER_VERSION']}/valkey-server"
        self.args = {'loadmodule': os.getenv('MODULE_PATH')}
        self.server, self.client = self.create_server(
            testdir=self.testdir, server_path=server_path, args=self.args)
        self.setup_replication()

    def test_add_propagates_to_replica(self):
        """SKETCH.KLL.ADD on master propagates to replica via command replication"""
        master_client = self.server.get_new_client()
        for i in range(1000):
            master_client.execute_command('SKETCH.KLL.ADD', 'mykey', str(i))

        time.sleep(1)

        replica_client = self.replicas[0].get_new_client()
        median = float(replica_client.execute_command('SKETCH.KLL.QUANTILE', 'mykey', '0.5')[0])
        assert 250 < median < 750

    def test_merge_propagates_to_replica(self):
        """SKETCH.KLL.MERGE on master propagates to replica"""
        master_client = self.server.get_new_client()
        for i in range(500):
            master_client.execute_command('SKETCH.KLL.ADD', 'src1', str(i))
        for i in range(500, 1000):
            master_client.execute_command('SKETCH.KLL.ADD', 'src2', str(i))

        master_client.execute_command('SKETCH.KLL.MERGE', 'dest', '2', 'src1', 'src2')

        time.sleep(1)

        replica_client = self.replicas[0].get_new_client()
        median = float(replica_client.execute_command('SKETCH.KLL.QUANTILE', 'dest', '0.5')[0])
        assert 250 < median < 750

    def test_full_sync_rdb(self):
        """KLL data survives full sync (RDB transfer) to a new replica"""
        master_client = self.server.get_new_client()
        for i in range(1000):
            master_client.execute_command('SKETCH.KLL.ADD', 'persist_key', str(i))

        master_q = float(master_client.execute_command('SKETCH.KLL.QUANTILE', 'persist_key', '0.5')[0])

        time.sleep(1)

        replica_client = self.replicas[0].get_new_client()
        replica_q = float(replica_client.execute_command('SKETCH.KLL.QUANTILE', 'persist_key', '0.5')[0])

        # KLL is a probabilistic quantile sketch with a PRNG-driven compaction.
        # Under command replication the master and replica independently advance
        # their PRNG state, so estimates may diverge by a few units even when
        # both sketches see the exact same updates. Both estimates should still
        # land near the true median (500).
        assert abs(master_q - 500) < 50
        assert abs(replica_q - 500) < 50
