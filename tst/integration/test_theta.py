"""Integration tests for SKETCH.THETA.* commands."""
import os
import time
import pytest
import logging
from datasketches_test_case import DataSketchesTestCase
from valkeytests.valkey_test_case import ReplicationTestCase
from valkeytests.conftest import resource_port_tracker
from valkey import ResponseError

logging.basicConfig(level=logging.DEBUG)


class TestThetaCreate(DataSketchesTestCase):

    def test_create_default(self):
        c = self.server.get_new_client()
        assert c.execute_command('SKETCH.THETA.CREATE', 'k') == b'OK'

    def test_create_custom_lgk(self):
        c = self.server.get_new_client()
        assert c.execute_command('SKETCH.THETA.CREATE', 'k', '14') == b'OK'

    def test_create_duplicate_key(self):
        c = self.server.get_new_client()
        c.execute_command('SKETCH.THETA.CREATE', 'k')
        with pytest.raises(ResponseError) as e:
            c.execute_command('SKETCH.THETA.CREATE', 'k')
        assert 'already exists' in str(e.value)

    def test_create_invalid_lgk(self):
        c = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            c.execute_command('SKETCH.THETA.CREATE', 'k', '2')
        assert 'lgK' in str(e.value)

    def test_create_wrong_type(self):
        c = self.server.get_new_client()
        c.set('k', 'hi')
        with pytest.raises(ResponseError) as e:
            c.execute_command('SKETCH.THETA.CREATE', 'k')
        assert 'WRONGTYPE' in str(e.value)


class TestThetaAdd(DataSketchesTestCase):

    def test_add_single(self):
        c = self.server.get_new_client()
        assert c.execute_command('SKETCH.THETA.ADD', 'k', 'a') == 1

    def test_add_multiple(self):
        c = self.server.get_new_client()
        assert c.execute_command('SKETCH.THETA.ADD', 'k', 'a', 'b', 'c') == 1

    def test_add_wrong_type(self):
        c = self.server.get_new_client()
        c.set('k', 'hi')
        with pytest.raises(ResponseError) as e:
            c.execute_command('SKETCH.THETA.ADD', 'k', 'a')
        assert 'WRONGTYPE' in str(e.value)


class TestThetaEst(DataSketchesTestCase):

    def test_est_nonexistent(self):
        c = self.server.get_new_client()
        assert c.execute_command('SKETCH.THETA.EST', 'nope') == b'0.00'

    def test_est_after_adds(self):
        c = self.server.get_new_client()
        for i in range(1000):
            c.execute_command('SKETCH.THETA.ADD', 'k', f'item{i}')
        est = float(c.execute_command('SKETCH.THETA.EST', 'k'))
        assert 500 < est < 2000

    def test_est_wrong_type(self):
        c = self.server.get_new_client()
        c.set('k', 'hi')
        with pytest.raises(ResponseError) as e:
            c.execute_command('SKETCH.THETA.EST', 'k')
        assert 'WRONGTYPE' in str(e.value)


class TestThetaGetrawSetraw(DataSketchesTestCase):

    def test_getraw_nonexistent(self):
        c = self.server.get_new_client()
        assert c.execute_command('SKETCH.THETA.GETRAW', 'nope') is None

    def test_setraw_roundtrip(self):
        c = self.server.get_new_client()
        for i in range(500):
            c.execute_command('SKETCH.THETA.ADD', 'src', f'item{i}')
        raw = c.execute_command('SKETCH.THETA.GETRAW', 'src')
        assert isinstance(raw, bytes) and len(raw) > 0

        assert c.execute_command('SKETCH.THETA.SETRAW', 'dst', raw) == b'OK'
        src_est = float(c.execute_command('SKETCH.THETA.EST', 'src'))
        dst_est = float(c.execute_command('SKETCH.THETA.EST', 'dst'))
        assert abs(src_est - dst_est) < 0.01

    def test_setraw_invalid(self):
        c = self.server.get_new_client()
        with pytest.raises(ResponseError):
            c.execute_command('SKETCH.THETA.SETRAW', 'k', b'invalid')


class TestThetaInfo(DataSketchesTestCase):

    def test_info_array(self):
        c = self.server.get_new_client()
        c.execute_command('SKETCH.THETA.ADD', 'k', 'a', 'b', 'c')
        result = c.execute_command('SKETCH.THETA.INFO', 'k')
        info = dict(zip(result[0::2], result[1::2]))
        assert info[b'algorithm'] == b'theta'
        assert info[b'lg_k'] == 12
        assert info[b'num_retained'] == 3
        assert info[b'is_empty'] == 0

    def test_info_nonexistent(self):
        c = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            c.execute_command('SKETCH.THETA.INFO', 'nope')
        assert 'no such key' in str(e.value).lower()


class TestThetaUnion(DataSketchesTestCase):

    def test_union_basic(self):
        c = self.server.get_new_client()
        for i in range(500):
            c.execute_command('SKETCH.THETA.ADD', 's1', f'i{i}')
        for i in range(500, 1000):
            c.execute_command('SKETCH.THETA.ADD', 's2', f'i{i}')
        assert c.execute_command('SKETCH.THETA.UNION', 'd', '2', 's1', 's2') == b'OK'
        est = float(c.execute_command('SKETCH.THETA.EST', 'd'))
        assert 500 < est < 2000

    def test_union_invalid_numkeys(self):
        c = self.server.get_new_client()
        c.execute_command('SKETCH.THETA.ADD', 's1', 'a')
        with pytest.raises(ResponseError):
            c.execute_command('SKETCH.THETA.UNION', 'd', '3', 's1')


class TestThetaInter(DataSketchesTestCase):

    def test_inter_basic(self):
        c = self.server.get_new_client()
        for i in range(1000):
            c.execute_command('SKETCH.THETA.ADD', 's1', f'i{i}')
        for i in range(500, 1500):
            c.execute_command('SKETCH.THETA.ADD', 's2', f'i{i}')
        assert c.execute_command('SKETCH.THETA.INTER', 'd', '2', 's1', 's2') == b'OK'
        est = float(c.execute_command('SKETCH.THETA.EST', 'd'))
        assert 250 < est < 750


class TestThetaDiff(DataSketchesTestCase):

    def test_diff_basic(self):
        c = self.server.get_new_client()
        for i in range(1000):
            c.execute_command('SKETCH.THETA.ADD', 'a', f'i{i}')
        for i in range(500, 1500):
            c.execute_command('SKETCH.THETA.ADD', 'b', f'i{i}')
        assert c.execute_command('SKETCH.THETA.DIFF', 'd', 'a', 'b') == b'OK'
        est = float(c.execute_command('SKETCH.THETA.EST', 'd'))
        assert 250 < est < 750

    def test_diff_self_is_empty(self):
        c = self.server.get_new_client()
        for i in range(100):
            c.execute_command('SKETCH.THETA.ADD', 'a', f'i{i}')
        c.execute_command('SKETCH.THETA.DIFF', 'd', 'a', 'a')
        assert c.execute_command('SKETCH.THETA.EST', 'd') == b'0.00'


class TestSketchInfoIncludesTheta(DataSketchesTestCase):

    def test_info_includes_theta(self):
        c = self.server.get_new_client()
        result = c.execute_command('SKETCH.INFO')
        algos = result[5]
        assert b'theta' in algos


class TestThetaReplication(ReplicationTestCase):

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
            m.execute_command('SKETCH.THETA.ADD', 'k', f'i{i}')
        time.sleep(1)
        r = self.replicas[0].get_new_client()
        est = float(r.execute_command('SKETCH.THETA.EST', 'k'))
        assert 100 < est < 400

    def test_full_sync_rdb(self):
        m = self.server.get_new_client()
        for i in range(500):
            m.execute_command('SKETCH.THETA.ADD', 'persist', f'i{i}')
        master_est = float(m.execute_command('SKETCH.THETA.EST', 'persist'))
        time.sleep(1)
        r = self.replicas[0].get_new_client()
        replica_est = float(r.execute_command('SKETCH.THETA.EST', 'persist'))
        assert abs(master_est - replica_est) < 0.01
