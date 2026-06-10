"""Integration tests for SKETCH.CMS.* commands."""
import pytest
import logging
from datasketches_test_case import DataSketchesTestCase
from valkeytests.conftest import resource_port_tracker
from valkey import ResponseError
from valkeytests.valkey_test_case import ReplicationTestCase

logging.basicConfig(level=logging.DEBUG)


class TestCountminCreate(DataSketchesTestCase):

    def test_create_default(self):
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.CMS.CREATE', 'mykey')
        assert result == b'OK'
        info = client.execute_command('SKETCH.CMS.INFO', 'mykey')
        info_dict = dict(zip(info[0::2], info[1::2]))
        assert info_dict[b'width'] == 2048
        assert info_dict[b'depth'] == 5

    def test_create_custom_dimensions(self):
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.CMS.CREATE', 'mykey', '256', '4')
        assert result == b'OK'
        info = client.execute_command('SKETCH.CMS.INFO', 'mykey')
        info_dict = dict(zip(info[0::2], info[1::2]))
        assert info_dict[b'width'] == 256
        assert info_dict[b'depth'] == 4

    def test_create_already_exists(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.CMS.CREATE', 'mykey')
        with pytest.raises(ResponseError, match="already exists"):
            client.execute_command('SKETCH.CMS.CREATE', 'mykey')

    def test_create_invalid_width(self):
        client = self.server.get_new_client()
        with pytest.raises(ResponseError, match="width"):
            client.execute_command('SKETCH.CMS.CREATE', 'mykey', '8', '5')

    def test_create_invalid_depth(self):
        client = self.server.get_new_client()
        with pytest.raises(ResponseError, match="depth"):
            client.execute_command('SKETCH.CMS.CREATE', 'mykey', '2048', '0')


class TestCountminAdd(DataSketchesTestCase):

    def test_add_creates_key(self):
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.CMS.ADD', 'mykey', 'a', 'b', 'c')
        assert result == 3

    def test_add_to_existing(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.CMS.CREATE', 'mykey')
        result = client.execute_command('SKETCH.CMS.ADD', 'mykey', 'apple')
        assert result == 1


class TestCountminEst(DataSketchesTestCase):

    def test_est_empty_key(self):
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.CMS.EST', 'nonexistent', 'a', 'b')
        assert result == [0, 0]

    def test_est_upper_bound(self):
        client = self.server.get_new_client()
        for _ in range(10):
            client.execute_command('SKETCH.CMS.ADD', 'mykey', 'apple')
        for _ in range(3):
            client.execute_command('SKETCH.CMS.ADD', 'mykey', 'banana')
        result = client.execute_command('SKETCH.CMS.EST', 'mykey', 'apple', 'banana')
        # Few distinct keys vs width 2048 -> estimates equal true counts.
        assert result[0] == 10
        assert result[1] == 3

    def test_est_absent_item(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.CMS.ADD', 'mykey', 'apple')
        result = client.execute_command('SKETCH.CMS.EST', 'mykey', 'absent')
        assert result == [0]


class TestCountminMerge(DataSketchesTestCase):

    def test_merge_basic(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.CMS.ADD', 'src1', 'x', 'x', 'x')
        client.execute_command('SKETCH.CMS.ADD', 'src2', 'x', 'y', 'y')
        result = client.execute_command('SKETCH.CMS.MERGE', 'dest', '2', 'src1', 'src2')
        assert result == b'OK'

        est = client.execute_command('SKETCH.CMS.EST', 'dest', 'x', 'y')
        assert est[0] == 4
        assert est[1] == 2

    def test_merge_numkeys_mismatch(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.CMS.ADD', 'src1', 'a')
        with pytest.raises(ResponseError, match="numkeys"):
            client.execute_command('SKETCH.CMS.MERGE', 'dest', '2', 'src1')

    def test_merge_nonexistent_source_ignored(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.CMS.ADD', 'src1', 'a', 'a')
        result = client.execute_command('SKETCH.CMS.MERGE', 'dest', '2', 'src1', 'nonexistent')
        assert result == b'OK'
        est = client.execute_command('SKETCH.CMS.EST', 'dest', 'a')
        assert est[0] == 2


class TestCountminInfo(DataSketchesTestCase):

    def test_info_basic(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.CMS.CREATE', 'mykey', '512', '4')
        client.execute_command('SKETCH.CMS.ADD', 'mykey', 'a', 'b', 'c')
        info = client.execute_command('SKETCH.CMS.INFO', 'mykey')
        info_dict = dict(zip(info[0::2], info[1::2]))
        assert info_dict[b'algorithm'] == b'countmin'
        assert info_dict[b'width'] == 512
        assert info_dict[b'depth'] == 4
        assert info_dict[b'seed'] == 9001
        assert info_dict[b'total_weight'] == 3
        assert info_dict[b'is_empty'] == 0

    def test_info_nonexistent(self):
        client = self.server.get_new_client()
        with pytest.raises(ResponseError, match="no such key"):
            client.execute_command('SKETCH.CMS.INFO', 'nonexistent')


class TestCountminGetrawSetraw(DataSketchesTestCase):

    def test_getraw_nonexistent(self):
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.CMS.GETRAW', 'nonexistent')
        assert result is None

    def test_getraw_setraw_roundtrip(self):
        client = self.server.get_new_client()
        client.execute_command('SKETCH.CMS.ADD', 'src', 'apple', 'apple', 'banana')
        raw = client.execute_command('SKETCH.CMS.GETRAW', 'src')
        assert raw is not None

        client.execute_command('SKETCH.CMS.SETRAW', 'dst', raw)
        est = client.execute_command('SKETCH.CMS.EST', 'dst', 'apple', 'banana')
        assert est[0] == 2
        assert est[1] == 1

    def test_setraw_invalid_data(self):
        client = self.server.get_new_client()
        with pytest.raises(ResponseError, match="invalid"):
            client.execute_command('SKETCH.CMS.SETRAW', 'mykey', b'garbage')


class TestCountminReplication(ReplicationTestCase):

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
        primary.execute_command('SKETCH.CMS.ADD', 'mykey', 'apple', 'apple', 'banana')

        time.sleep(1)

        replica = self.replicas[0].get_new_client()
        est = replica.execute_command('SKETCH.CMS.EST', 'mykey', 'apple', 'banana')
        assert est[0] == 2
        assert est[1] == 1

    def test_merge_propagates(self):
        import time
        primary = self.server.get_new_client()
        primary.execute_command('SKETCH.CMS.ADD', 'src1', 'x', 'x')
        primary.execute_command('SKETCH.CMS.ADD', 'src2', 'x', 'y')
        primary.execute_command('SKETCH.CMS.MERGE', 'dest', '2', 'src1', 'src2')

        time.sleep(1)

        replica = self.replicas[0].get_new_client()
        est = replica.execute_command('SKETCH.CMS.EST', 'dest', 'x', 'y')
        assert est[0] == 3
        assert est[1] == 1


class TestSketchInfoIncludesCountmin(DataSketchesTestCase):

    def test_info_includes_countmin(self):
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.INFO')
        info_dict = dict(zip(result[0::2], result[1::2]))
        assert b'countmin' in info_dict[b'algorithms']
