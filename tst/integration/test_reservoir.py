"""Integration tests for SKETCH.RESERVOIR.* commands."""
import time
import pytest
import logging
from datasketches_test_case import DataSketchesTestCase
from valkeytests.valkey_test_case import ReplicationTestCase
from valkeytests.conftest import resource_port_tracker
from valkey import ResponseError

logging.basicConfig(level=logging.DEBUG)


class TestReservoirCreate(DataSketchesTestCase):

    def test_create_default_k(self):
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.RESERVOIR.CREATE', 'mykey')
        assert result == b'OK'

    def test_create_custom_k(self):
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.RESERVOIR.CREATE', 'mykey', '50')
        assert result == b'OK'

    def test_create_duplicate_key(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.RESERVOIR.CREATE', 'mykey')
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.RESERVOIR.CREATE', 'mykey')
        assert 'already exists' in str(e.value)

    def test_create_invalid_k_low(self):
        client = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.RESERVOIR.CREATE', 'mykey', '0')
        assert 'k' in str(e.value)

    def test_create_invalid_k_high(self):
        client = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.RESERVOIR.CREATE', 'mykey', '2000000')
        assert 'k' in str(e.value)

    def test_create_wrong_type(self):
        client = self.server.get_new_client()
        client.set('mykey', 'hello')
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.RESERVOIR.CREATE', 'mykey')
        assert 'WRONGTYPE' in str(e.value)


class TestReservoirAdd(DataSketchesTestCase):

    def test_add_single_item(self):
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.RESERVOIR.ADD', 'mykey', 'item1')
        assert result == 1

    def test_add_multiple_items(self):
        client = self.server.get_new_client()
        result = client.execute_command(
            'SKETCH.RESERVOIR.ADD', 'mykey', 'a', 'b', 'c', 'd')
        assert result == 1

    def test_add_to_existing_key(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.RESERVOIR.ADD', 'mykey', 'item1')
        result = client.execute_command(
            'SKETCH.RESERVOIR.ADD', 'mykey', 'item2')
        assert result == 1

    def test_add_wrong_type(self):
        client = self.server.get_new_client()
        client.set('mykey', 'hello')
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.RESERVOIR.ADD', 'mykey', 'x')
        assert 'WRONGTYPE' in str(e.value)

    def test_add_no_items(self):
        client = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.RESERVOIR.ADD', 'mykey')
        assert 'wrong number of arguments' in str(e.value).lower()


class TestReservoirSample(DataSketchesTestCase):

    def test_sample_nonexistent_key(self):
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.RESERVOIR.SAMPLE', 'nokey', '5')
        assert result == []

    def test_sample_under_capacity_returns_all(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.RESERVOIR.CREATE', 'mykey', '100')
        for i in range(5):
            client.execute_command('SKETCH.RESERVOIR.ADD', 'mykey', f'item{i}')
        result = client.execute_command('SKETCH.RESERVOIR.SAMPLE', 'mykey', '100')
        assert isinstance(result, list)
        assert len(result) == 5

    def test_sample_partial(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.RESERVOIR.CREATE', 'mykey', '50')
        for i in range(50):
            client.execute_command('SKETCH.RESERVOIR.ADD', 'mykey', f'item{i}')
        result = client.execute_command('SKETCH.RESERVOIR.SAMPLE', 'mykey', '7')
        assert len(result) == 7

    def test_sample_zero(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.RESERVOIR.ADD', 'mykey', 'a')
        result = client.execute_command('SKETCH.RESERVOIR.SAMPLE', 'mykey', '0')
        assert result == []

    def test_sample_over_capacity_returns_at_most_k(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.RESERVOIR.CREATE', 'mykey', '10')
        for i in range(1000):
            client.execute_command('SKETCH.RESERVOIR.ADD', 'mykey', f'item{i}')
        result = client.execute_command('SKETCH.RESERVOIR.SAMPLE', 'mykey', '100')
        assert len(result) == 10


class TestReservoirGetraw(DataSketchesTestCase):

    def test_getraw_nonexistent_key(self):
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.RESERVOIR.GETRAW', 'nokey')
        assert result is None

    def test_getraw_returns_bytes(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.RESERVOIR.ADD', 'mykey', 'item1', 'item2')
        result = client.execute_command('SKETCH.RESERVOIR.GETRAW', 'mykey')
        assert isinstance(result, bytes)
        assert len(result) > 0

    def test_getraw_wrong_type(self):
        client = self.server.get_new_client()
        client.set('mykey', 'hello')
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.RESERVOIR.GETRAW', 'mykey')
        assert 'WRONGTYPE' in str(e.value)


class TestReservoirSetraw(DataSketchesTestCase):

    def test_setraw_roundtrip(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.RESERVOIR.CREATE', 'src', '20')
        for i in range(50):
            client.execute_command('SKETCH.RESERVOIR.ADD', 'src', f'item{i}')
        raw = client.execute_command('SKETCH.RESERVOIR.GETRAW', 'src')

        result = client.execute_command('SKETCH.RESERVOIR.SETRAW', 'dst', raw)
        assert result == b'OK'

        src_info = client.execute_command('SKETCH.RESERVOIR.INFO', 'src')
        dst_info = client.execute_command('SKETCH.RESERVOIR.INFO', 'dst')
        src_d = dict(zip(src_info[0::2], src_info[1::2]))
        dst_d = dict(zip(dst_info[0::2], dst_info[1::2]))
        assert src_d[b'k'] == dst_d[b'k']
        assert src_d[b'n'] == dst_d[b'n']
        assert src_d[b'num_samples'] == dst_d[b'num_samples']

    def test_setraw_invalid_data(self):
        client = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            client.execute_command(
                'SKETCH.RESERVOIR.SETRAW', 'mykey', b'invalid_data')
        assert 'invalid' in str(e.value).lower() or 'ERR' in str(e.value)

    def test_setraw_wrong_type(self):
        client = self.server.get_new_client()
        client.set('mykey', 'hello')
        with pytest.raises(ResponseError) as e:
            client.execute_command(
                'SKETCH.RESERVOIR.SETRAW', 'mykey', b'\x00\x01')
        assert 'WRONGTYPE' in str(e.value)


class TestReservoirInfo(DataSketchesTestCase):

    def test_info_returns_array(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.RESERVOIR.ADD', 'mykey', 'a', 'b', 'c')
        result = client.execute_command('SKETCH.RESERVOIR.INFO', 'mykey')
        info = dict(zip(result[0::2], result[1::2]))
        assert info[b'algorithm'] == b'reservoir'
        assert info[b'k'] == 1000
        assert info[b'n'] == 3
        assert info[b'num_samples'] == 3
        assert info[b'is_empty'] == 0

    def test_info_empty_sketch(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.RESERVOIR.CREATE', 'mykey', '20')
        result = client.execute_command('SKETCH.RESERVOIR.INFO', 'mykey')
        info = dict(zip(result[0::2], result[1::2]))
        assert info[b'is_empty'] == 1
        assert info[b'k'] == 20
        assert info[b'n'] == 0
        assert info[b'num_samples'] == 0

    def test_info_nonexistent_key(self):
        client = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.RESERVOIR.INFO', 'nokey')
        assert 'no such key' in str(e.value).lower()

    def test_info_wrong_type(self):
        client = self.server.get_new_client()
        client.set('mykey', 'hello')
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.RESERVOIR.INFO', 'mykey')
        assert 'WRONGTYPE' in str(e.value)


class TestSketchInfoIncludesReservoir(DataSketchesTestCase):

    def test_sketch_info_includes_reservoir(self):
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.INFO')
        assert result[4] == b'algorithms'
        assert b'reservoir' in result[5]


class TestReservoirReplication(ReplicationTestCase):
    """Tests for primary-driven SETRAW replication of randomized ADD."""

    @pytest.fixture(autouse=True)
    def setup_test(self, setup):
        import os
        server_path = (
            f"{os.path.dirname(os.path.realpath(__file__))}"
            f"/.build/binaries/{os.environ['SERVER_VERSION']}/valkey-server"
        )
        self.args = {'loadmodule': os.getenv('MODULE_PATH')}
        self.server, self.client = self.create_server(
            testdir=self.testdir, server_path=server_path, args=self.args)
        self.setup_replication()

    def test_add_propagates_to_replica(self):
        master_client = self.server.get_new_client()
        master_client.execute_command('SKETCH.RESERVOIR.CREATE', 'mykey', '20')
        for i in range(200):
            master_client.execute_command(
                'SKETCH.RESERVOIR.ADD', 'mykey', f'item{i}')

        time.sleep(1)

        replica_client = self.replicas[0].get_new_client()
        m_info = master_client.execute_command('SKETCH.RESERVOIR.INFO', 'mykey')
        r_info = replica_client.execute_command('SKETCH.RESERVOIR.INFO', 'mykey')
        m_d = dict(zip(m_info[0::2], m_info[1::2]))
        r_d = dict(zip(r_info[0::2], r_info[1::2]))
        assert m_d[b'n'] == r_d[b'n']
        assert m_d[b'num_samples'] == r_d[b'num_samples']

        m_raw = master_client.execute_command('SKETCH.RESERVOIR.GETRAW', 'mykey')
        r_raw = replica_client.execute_command('SKETCH.RESERVOIR.GETRAW', 'mykey')
        assert m_raw == r_raw

    def test_full_sync_rdb(self):
        master_client = self.server.get_new_client()
        master_client.execute_command('SKETCH.RESERVOIR.CREATE', 'persist_key', '50')
        for i in range(500):
            master_client.execute_command(
                'SKETCH.RESERVOIR.ADD', 'persist_key', f'item{i}')

        time.sleep(1)

        replica_client = self.replicas[0].get_new_client()
        m_raw = master_client.execute_command(
            'SKETCH.RESERVOIR.GETRAW', 'persist_key')
        r_raw = replica_client.execute_command(
            'SKETCH.RESERVOIR.GETRAW', 'persist_key')
        assert m_raw == r_raw
