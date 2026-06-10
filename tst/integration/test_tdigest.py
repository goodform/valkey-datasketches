"""Integration tests for SKETCH.TDIGEST.* commands."""

import os
import time

import pytest

from datasketches_test_case import DataSketchesTestCase
from valkey import ResponseError
from valkeytests.conftest import resource_port_tracker  # noqa: F401
from valkeytests.valkey_test_case import ReplicationTestCase


def info_to_dict(reply):
    return {reply[i]: reply[i + 1] for i in range(0, len(reply), 2)}


def as_floats(reply):
    return [float(v) for v in reply]


class TestTdigest(DataSketchesTestCase):

    def test_create_add_quantile_and_info(self):
        client = self.server.get_new_client()
        assert client.execute_command('SKETCH.TDIGEST.CREATE', 'td', '200') == b'OK'
        assert client.execute_command('SKETCH.TDIGEST.ADD', 'td', '1.0', '2.0', '3.0', '4.0') == 1

        result = as_floats(client.execute_command('SKETCH.TDIGEST.QUANTILE', 'td', '0.0', '0.5', '1.0'))
        assert result[0] == 1.0
        assert result[2] == 4.0
        assert 1.0 <= result[1] <= 4.0

        info = info_to_dict(client.execute_command('SKETCH.TDIGEST.INFO', 'td'))
        assert info[b'algorithm'] == b'tdigest'
        assert info[b'compression'] == 200
        assert info[b'n'] == 4
        assert float(info[b'min']) == 1.0
        assert float(info[b'max']) == 4.0
        assert info[b'is_empty'] == 0

    def test_merge_and_setraw_roundtrip(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.TDIGEST.ADD', 'src1', '1.0', '5.0', '9.0')
        client.execute_command('SKETCH.TDIGEST.ADD', 'src2', '2.0', '4.0', '6.0', '8.0')

        assert client.execute_command('SKETCH.TDIGEST.MERGE', 'dest', 'src1', 'src2') == b'OK'
        raw = client.execute_command('SKETCH.TDIGEST.GETRAW', 'dest')
        assert raw is not None

        assert client.execute_command('SKETCH.TDIGEST.SETRAW', 'clone', raw) == b'OK'
        assert client.execute_command('SKETCH.TDIGEST.GETRAW', 'clone') == raw
        median = as_floats(client.execute_command('SKETCH.TDIGEST.QUANTILE', 'clone', '0.5'))[0]
        assert 1.0 <= median <= 9.0

    def test_invalid_quantile_rank_errors(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.TDIGEST.ADD', 'td', '1.0', '2.0')
        with pytest.raises(ResponseError, match='rank must be between 0 and 1'):
            client.execute_command('SKETCH.TDIGEST.QUANTILE', 'td', '1.5')

    def test_info_includes_tdigest(self):
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.INFO')
        assert b'tdigest' in result[5]


class TestTdigestReplication(ReplicationTestCase):

    @pytest.fixture(autouse=True)
    def setup_test(self, setup):
        server_path = f"{os.path.dirname(os.path.realpath(__file__))}/.build/binaries/{os.environ['SERVER_VERSION']}/valkey-server"
        self.args = {'loadmodule': os.getenv('MODULE_PATH')}
        self.server, self.client = self.create_server(
            testdir=self.testdir, server_path=server_path, args=self.args)
        self.setup_replication()

    def test_add_propagates_to_replica(self):
        master = self.server.get_new_client()
        master.execute_command('SKETCH.TDIGEST.ADD', 'td', '1.0', '2.0', '3.0', '4.0', '5.0')

        time.sleep(1)

        replica = self.replicas[0].get_new_client()
        median = as_floats(replica.execute_command('SKETCH.TDIGEST.QUANTILE', 'td', '0.5'))[0]
        assert 1.0 <= median <= 5.0
        assert replica.execute_command('SKETCH.TDIGEST.GETRAW', 'td') == master.execute_command('SKETCH.TDIGEST.GETRAW', 'td')

    def test_full_sync_rdb(self):
        master = self.server.get_new_client()
        for value in range(1, 21):
            master.execute_command('SKETCH.TDIGEST.ADD', 'persist', str(float(value)))
        master_raw = master.execute_command('SKETCH.TDIGEST.GETRAW', 'persist')

        time.sleep(1)

        replica = self.replicas[0].get_new_client()
        assert replica.execute_command('SKETCH.TDIGEST.GETRAW', 'persist') == master_raw
        median = as_floats(replica.execute_command('SKETCH.TDIGEST.QUANTILE', 'persist', '0.5'))[0]
        assert 1.0 <= median <= 20.0
