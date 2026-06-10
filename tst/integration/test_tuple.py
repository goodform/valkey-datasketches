"""Integration tests for SKETCH.TUPLE.* commands."""

import os
import time

import pytest

from datasketches_test_case import DataSketchesTestCase
from valkey import ResponseError
from valkeytests.conftest import resource_port_tracker  # noqa: F401
from valkeytests.valkey_test_case import ReplicationTestCase


def info_to_dict(reply):
    return {reply[i]: reply[i + 1] for i in range(0, len(reply), 2)}


class TestTuple(DataSketchesTestCase):

    def test_create_duplicate_key(self):
        client = self.server.get_new_client()
        assert client.execute_command('SKETCH.TUPLE.CREATE', 'dup') == b'OK'
        with pytest.raises(ResponseError) as exc:
            client.execute_command('SKETCH.TUPLE.CREATE', 'dup')
        assert 'already exists' in str(exc.value)

    def test_add_invalid_double(self):
        client = self.server.get_new_client()
        with pytest.raises(ResponseError) as exc:
            client.execute_command('SKETCH.TUPLE.ADD', 'tp', 'item:a', 'oops')
        assert 'double' in str(exc.value).lower()

    def test_add_est_estsum_and_info(self):
        client = self.server.get_new_client()
        assert client.execute_command('SKETCH.TUPLE.CREATE', 'tp', '10', '7') == b'OK'
        assert client.execute_command('SKETCH.TUPLE.ADD', 'tp', 'item:a', '1.5') == 1
        assert client.execute_command('SKETCH.TUPLE.ADD', 'tp', 'item:b', '2.0') == 1
        assert client.execute_command('SKETCH.TUPLE.ADD', 'tp', 'item:a', '3.0') == 1

        assert float(client.execute_command('SKETCH.TUPLE.EST', 'tp')) == 2.0
        assert float(client.execute_command('SKETCH.TUPLE.ESTSUM', 'tp')) == 6.5

        info = info_to_dict(client.execute_command('SKETCH.TUPLE.INFO', 'tp'))
        assert info[b'algorithm'] == b'tuple'
        assert info[b'lg_k'] == 10
        assert info[b'seed'] == 7
        assert float(info[b'estimate']) == 2.0
        assert float(info[b'est_sum']) == 6.5
        assert info[b'num_entries'] == 2
        assert info[b'is_empty'] == 0

    def test_union_inter_diff_and_setraw_roundtrip(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.TUPLE.ADD', 'src1', 'a', '1.0')
        client.execute_command('SKETCH.TUPLE.ADD', 'src1', 'b', '2.0')
        client.execute_command('SKETCH.TUPLE.ADD', 'src2', 'b', '5.0')
        client.execute_command('SKETCH.TUPLE.ADD', 'src2', 'c', '7.0')

        assert client.execute_command('SKETCH.TUPLE.UNION', 'u', 'src1', 'src2') == b'OK'
        assert client.execute_command('SKETCH.TUPLE.INTER', 'i', 'src1', 'src2') == b'OK'
        assert client.execute_command('SKETCH.TUPLE.DIFF', 'd', 'src1', 'src2') == b'OK'

        assert float(client.execute_command('SKETCH.TUPLE.EST', 'u')) == 3.0
        assert float(client.execute_command('SKETCH.TUPLE.ESTSUM', 'u')) == 15.0
        assert float(client.execute_command('SKETCH.TUPLE.EST', 'i')) == 1.0
        assert float(client.execute_command('SKETCH.TUPLE.ESTSUM', 'i')) == 7.0
        assert float(client.execute_command('SKETCH.TUPLE.EST', 'd')) == 1.0
        assert float(client.execute_command('SKETCH.TUPLE.ESTSUM', 'd')) == 1.0

        raw = client.execute_command('SKETCH.TUPLE.GETRAW', 'u')
        assert raw is not None
        assert client.execute_command('SKETCH.TUPLE.SETRAW', 'clone', raw) == b'OK'
        assert client.execute_command('SKETCH.TUPLE.GETRAW', 'clone') == raw
        assert float(client.execute_command('SKETCH.TUPLE.ESTSUM', 'clone')) == 15.0

    def test_info_includes_tuple(self):
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.INFO')
        assert b'tuple' in result[5]


class TestTupleReplication(ReplicationTestCase):

    @pytest.fixture(autouse=True)
    def setup_test(self, setup):
        server_path = f"{os.path.dirname(os.path.realpath(__file__))}/.build/binaries/{os.environ['SERVER_VERSION']}/valkey-server"
        self.args = {'loadmodule': os.getenv('MODULE_PATH')}
        self.server, self.client = self.create_server(
            testdir=self.testdir, server_path=server_path, args=self.args)
        self.setup_replication()

    def test_add_propagates_to_replica(self):
        master = self.server.get_new_client()
        master.execute_command('SKETCH.TUPLE.ADD', 'tp', 'apple', '1.5')
        master.execute_command('SKETCH.TUPLE.ADD', 'tp', 'banana', '2.5')
        master.execute_command('SKETCH.TUPLE.ADD', 'tp', 'apple', '1.0')

        time.sleep(1)

        replica = self.replicas[0].get_new_client()
        assert float(replica.execute_command('SKETCH.TUPLE.EST', 'tp')) == 2.0
        assert float(replica.execute_command('SKETCH.TUPLE.ESTSUM', 'tp')) == 5.0
        assert replica.execute_command('SKETCH.TUPLE.GETRAW', 'tp') == master.execute_command('SKETCH.TUPLE.GETRAW', 'tp')

    def test_full_sync_rdb(self):
        master = self.server.get_new_client()
        master.execute_command('SKETCH.TUPLE.ADD', 'persist', 'x', '1.0')
        master.execute_command('SKETCH.TUPLE.ADD', 'persist', 'y', '2.0')
        master.execute_command('SKETCH.TUPLE.ADD', 'persist', 'z', '4.0')
        master_raw = master.execute_command('SKETCH.TUPLE.GETRAW', 'persist')

        time.sleep(1)

        replica = self.replicas[0].get_new_client()
        assert replica.execute_command('SKETCH.TUPLE.GETRAW', 'persist') == master_raw
        assert float(replica.execute_command('SKETCH.TUPLE.ESTSUM', 'persist')) == 7.0
