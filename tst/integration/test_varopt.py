"""Integration tests for SKETCH.VAROPT.* commands."""

import os
import time

import pytest

from datasketches_test_case import DataSketchesTestCase
from valkeytests.conftest import resource_port_tracker  # noqa: F401
from valkeytests.valkey_test_case import ReplicationTestCase


def info_to_dict(reply):
    return {reply[i]: reply[i + 1] for i in range(0, len(reply), 2)}


class TestVaropt(DataSketchesTestCase):

    def test_create_add_sample_and_info(self):
        client = self.server.get_new_client()
        assert client.execute_command('SKETCH.VAROPT.CREATE', 'vo', '2') == b'OK'
        assert client.execute_command('SKETCH.VAROPT.ADD', 'vo', 'item:1', '1.0') == 1
        assert client.execute_command('SKETCH.VAROPT.ADD', 'vo', 'item:2', '2.0') == 1
        assert client.execute_command('SKETCH.VAROPT.ADD', 'vo', 'item:3', '3.0') == 1
        assert client.execute_command('SKETCH.VAROPT.ADD', 'vo', 'item:4', '4.0') == 1

        sample = client.execute_command('SKETCH.VAROPT.SAMPLE', 'vo', '10')
        assert len(sample) == 2
        assert set(sample).issubset({b'item:1', b'item:2', b'item:3', b'item:4'})

        info = info_to_dict(client.execute_command('SKETCH.VAROPT.INFO', 'vo'))
        assert info[b'algorithm'] == b'varopt'
        assert info[b'capacity'] == 2
        assert info[b'n'] == 4
        assert info[b'num_samples'] == 2
        assert float(info[b'total_weight']) == 10.0
        assert info[b'is_empty'] == 0

    def test_merge_and_setraw_roundtrip(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.VAROPT.CREATE', 'src1', '2')
        client.execute_command('SKETCH.VAROPT.CREATE', 'src2', '2')
        client.execute_command('SKETCH.VAROPT.ADD', 'src1', 'a', '1.0')
        client.execute_command('SKETCH.VAROPT.ADD', 'src1', 'b', '2.0')
        client.execute_command('SKETCH.VAROPT.ADD', 'src2', 'c', '4.0')
        client.execute_command('SKETCH.VAROPT.ADD', 'src2', 'd', '8.0')

        assert client.execute_command('SKETCH.VAROPT.MERGE', 'dest', 'src1', 'src2') == b'OK'
        raw = client.execute_command('SKETCH.VAROPT.GETRAW', 'dest')
        assert raw is not None

        assert client.execute_command('SKETCH.VAROPT.SETRAW', 'clone', raw) == b'OK'
        assert client.execute_command('SKETCH.VAROPT.GETRAW', 'clone') == raw
        assert client.execute_command('SKETCH.VAROPT.SAMPLE', 'clone', '10') == client.execute_command('SKETCH.VAROPT.SAMPLE', 'dest', '10')

    def test_info_includes_varopt(self):
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.INFO')
        assert b'varopt' in result[5]


class TestVaroptReplication(ReplicationTestCase):

    @pytest.fixture(autouse=True)
    def setup_test(self, setup):
        server_path = f"{os.path.dirname(os.path.realpath(__file__))}/.build/binaries/{os.environ['SERVER_VERSION']}/valkey-server"
        self.args = {'loadmodule': os.getenv('MODULE_PATH')}
        self.server, self.client = self.create_server(
            testdir=self.testdir, server_path=server_path, args=self.args)
        self.setup_replication()

    def test_add_propagates_to_replica(self):
        master = self.server.get_new_client()
        master.execute_command('SKETCH.VAROPT.CREATE', 'vo', '3')
        master.execute_command('SKETCH.VAROPT.ADD', 'vo', 'a', '1.0')
        master.execute_command('SKETCH.VAROPT.ADD', 'vo', 'b', '2.0')
        master.execute_command('SKETCH.VAROPT.ADD', 'vo', 'c', '3.0')
        master.execute_command('SKETCH.VAROPT.ADD', 'vo', 'd', '4.0')

        time.sleep(1)

        replica = self.replicas[0].get_new_client()
        # var_opt_sketch internal state is rebuilt on deserialize, so the
        # exact retained samples may differ between primary and replica even
        # though the logical stream stats agree.
        master_info = info_to_dict(master.execute_command('SKETCH.VAROPT.INFO', 'vo'))
        replica_info = info_to_dict(replica.execute_command('SKETCH.VAROPT.INFO', 'vo'))
        assert master_info[b'n'] == replica_info[b'n']
        assert master_info[b'num_samples'] == replica_info[b'num_samples']
        assert master_info[b'capacity'] == replica_info[b'capacity']

    def test_full_sync_rdb(self):
        master = self.server.get_new_client()
        master.execute_command('SKETCH.VAROPT.CREATE', 'persist', '2')
        master.execute_command('SKETCH.VAROPT.ADD', 'persist', 'x', '1.0')
        master.execute_command('SKETCH.VAROPT.ADD', 'persist', 'y', '5.0')
        master.execute_command('SKETCH.VAROPT.ADD', 'persist', 'z', '10.0')

        time.sleep(1)

        replica = self.replicas[0].get_new_client()
        master_info = info_to_dict(master.execute_command('SKETCH.VAROPT.INFO', 'persist'))
        replica_info = info_to_dict(replica.execute_command('SKETCH.VAROPT.INFO', 'persist'))
        assert master_info[b'n'] == replica_info[b'n']
        assert master_info[b'num_samples'] == replica_info[b'num_samples']
        assert master_info[b'capacity'] == replica_info[b'capacity']
