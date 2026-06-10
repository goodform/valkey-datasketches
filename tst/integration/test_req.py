"""Integration tests for SKETCH.REQ.* commands."""
import os
import time
import pytest
import logging
from datasketches_test_case import DataSketchesTestCase
from valkeytests.valkey_test_case import ReplicationTestCase
from valkeytests.conftest import resource_port_tracker
from valkey import ResponseError

logging.basicConfig(level=logging.DEBUG)


class TestReqCreate(DataSketchesTestCase):

    def test_create_default(self):
        c = self.server.get_new_client()
        assert c.execute_command('SKETCH.REQ.CREATE', 'k') == b'OK'

    def test_create_custom_k(self):
        c = self.server.get_new_client()
        assert c.execute_command('SKETCH.REQ.CREATE', 'k', '50') == b'OK'

    def test_create_duplicate_key(self):
        c = self.server.get_new_client()
        c.execute_command('SKETCH.REQ.CREATE', 'k')
        with pytest.raises(ResponseError) as e:
            c.execute_command('SKETCH.REQ.CREATE', 'k')
        assert 'already exists' in str(e.value)

    def test_create_invalid_k_low(self):
        c = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            c.execute_command('SKETCH.REQ.CREATE', 'k', '2')
        assert 'k' in str(e.value)

    def test_create_invalid_k_high(self):
        c = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            c.execute_command('SKETCH.REQ.CREATE', 'k', '2000')
        assert 'k' in str(e.value)

    def test_create_wrong_type(self):
        c = self.server.get_new_client()
        c.set('k', 'hi')
        with pytest.raises(ResponseError) as e:
            c.execute_command('SKETCH.REQ.CREATE', 'k')
        assert 'WRONGTYPE' in str(e.value)


class TestReqAdd(DataSketchesTestCase):

    def test_add_single(self):
        c = self.server.get_new_client()
        assert c.execute_command('SKETCH.REQ.ADD', 'k', '3.14') == 1

    def test_add_multiple(self):
        c = self.server.get_new_client()
        assert c.execute_command('SKETCH.REQ.ADD', 'k', '1', '2', '3', '4') == 1

    def test_add_invalid_double(self):
        c = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            c.execute_command('SKETCH.REQ.ADD', 'k', 'not_a_number')
        assert 'double' in str(e.value).lower()

    def test_add_wrong_type(self):
        c = self.server.get_new_client()
        c.set('k', 'hi')
        with pytest.raises(ResponseError) as e:
            c.execute_command('SKETCH.REQ.ADD', 'k', '1.0')
        assert 'WRONGTYPE' in str(e.value)


class TestReqQuantile(DataSketchesTestCase):

    def test_quantile_basic(self):
        c = self.server.get_new_client()
        for i in range(1000):
            c.execute_command('SKETCH.REQ.ADD', 'k', str(i))
        result = c.execute_command('SKETCH.REQ.QUANTILE', 'k', '0.5', '0.9', '0.99')
        assert len(result) == 3
        median = float(result[0])
        assert 400 < median < 600

    def test_quantile_invalid_rank(self):
        c = self.server.get_new_client()
        c.execute_command('SKETCH.REQ.ADD', 'k', '1.0')
        with pytest.raises(ResponseError) as e:
            c.execute_command('SKETCH.REQ.QUANTILE', 'k', '1.5')
        assert 'rank' in str(e.value).lower()

    def test_quantile_nonexistent(self):
        c = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            c.execute_command('SKETCH.REQ.QUANTILE', 'nope', '0.5')
        assert 'no such key' in str(e.value).lower()


class TestReqRank(DataSketchesTestCase):

    def test_rank_basic(self):
        c = self.server.get_new_client()
        for i in range(1000):
            c.execute_command('SKETCH.REQ.ADD', 'k', str(i))
        result = c.execute_command('SKETCH.REQ.RANK', 'k', '500')
        assert len(result) == 1
        rank_mid = float(result[0])
        assert 0.4 < rank_mid < 0.6

    def test_rank_nonexistent(self):
        c = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            c.execute_command('SKETCH.REQ.RANK', 'nope', '5')
        assert 'no such key' in str(e.value).lower()


class TestReqMerge(DataSketchesTestCase):

    def test_merge_basic(self):
        c = self.server.get_new_client()
        for i in range(500):
            c.execute_command('SKETCH.REQ.ADD', 's1', str(i))
        for i in range(500, 1000):
            c.execute_command('SKETCH.REQ.ADD', 's2', str(i))
        assert c.execute_command('SKETCH.REQ.MERGE', 'd', '2', 's1', 's2') == b'OK'
        result = c.execute_command('SKETCH.REQ.QUANTILE', 'd', '0.5')
        median = float(result[0])
        assert 400 < median < 600

    def test_merge_invalid_numkeys(self):
        c = self.server.get_new_client()
        c.execute_command('SKETCH.REQ.ADD', 's1', '1')
        with pytest.raises(ResponseError):
            c.execute_command('SKETCH.REQ.MERGE', 'd', '3', 's1')


class TestReqGetrawSetraw(DataSketchesTestCase):

    def test_getraw_nonexistent(self):
        c = self.server.get_new_client()
        assert c.execute_command('SKETCH.REQ.GETRAW', 'nope') is None

    def test_setraw_roundtrip(self):
        c = self.server.get_new_client()
        for i in range(500):
            c.execute_command('SKETCH.REQ.ADD', 'src', str(i))
        raw = c.execute_command('SKETCH.REQ.GETRAW', 'src')
        assert isinstance(raw, bytes) and len(raw) > 0

        assert c.execute_command('SKETCH.REQ.SETRAW', 'dst', raw) == b'OK'
        src_q = float(c.execute_command('SKETCH.REQ.QUANTILE', 'src', '0.5')[0])
        dst_q = float(c.execute_command('SKETCH.REQ.QUANTILE', 'dst', '0.5')[0])
        assert abs(src_q - dst_q) < 0.001

    def test_setraw_invalid(self):
        c = self.server.get_new_client()
        with pytest.raises(ResponseError):
            c.execute_command('SKETCH.REQ.SETRAW', 'k', b'invalid')


class TestReqInfo(DataSketchesTestCase):

    def test_info_array(self):
        c = self.server.get_new_client()
        c.execute_command('SKETCH.REQ.ADD', 'k', '1.0', '2.0', '3.0')
        result = c.execute_command('SKETCH.REQ.INFO', 'k')
        info = dict(zip(result[0::2], result[1::2]))
        assert info[b'algorithm'] == b'req'
        assert info[b'k'] == 12
        assert info[b'n'] == 3

    def test_info_nonexistent(self):
        c = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            c.execute_command('SKETCH.REQ.INFO', 'nope')
        assert 'no such key' in str(e.value).lower()


class TestSketchInfoIncludesReq(DataSketchesTestCase):

    def test_info_includes_req(self):
        c = self.server.get_new_client()
        result = c.execute_command('SKETCH.INFO')
        algos = result[5]
        assert b'req' in algos


class TestReqReplication(ReplicationTestCase):

    @pytest.fixture(autouse=True)
    def setup_test(self, setup):
        server_path = f"{os.path.dirname(os.path.realpath(__file__))}/.build/binaries/{os.environ['SERVER_VERSION']}/valkey-server"
        self.args = {'loadmodule': os.getenv('MODULE_PATH')}
        self.server, self.client = self.create_server(
            testdir=self.testdir, server_path=server_path, args=self.args)
        self.setup_replication()

    def test_add_propagates(self):
        m = self.server.get_new_client()
        for i in range(200):
            m.execute_command('SKETCH.REQ.ADD', 'k', str(i))
        time.sleep(1)
        r = self.replicas[0].get_new_client()
        median = float(r.execute_command('SKETCH.REQ.QUANTILE', 'k', '0.5')[0])
        assert 50 < median < 150

    def test_full_sync_rdb(self):
        m = self.server.get_new_client()
        for i in range(500):
            m.execute_command('SKETCH.REQ.ADD', 'persist', str(i))
        master_q = float(m.execute_command('SKETCH.REQ.QUANTILE', 'persist', '0.5')[0])
        time.sleep(1)
        r = self.replicas[0].get_new_client()
        replica_q = float(r.execute_command('SKETCH.REQ.QUANTILE', 'persist', '0.5')[0])
        # REQ uses a randomized compaction; under command replication the
        # master and replica PRNG states diverge. Both estimates should still
        # land close to the true median (250).
        assert abs(master_q - 250) < 25
        assert abs(replica_q - 250) < 25
