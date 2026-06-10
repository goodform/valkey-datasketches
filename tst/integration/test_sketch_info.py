"""
Integration tests for SKETCH.INFO command.
"""
import pytest
import logging
from datasketches_test_case import DataSketchesTestCase
from valkeytests.conftest import resource_port_tracker
from valkey import ResponseError

logging.basicConfig(level=logging.DEBUG)


class TestSketchInfo(DataSketchesTestCase):

    def test_sketch_info_returns_module_name(self):
        """SKETCH.INFO should return module_name = datasketches"""
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.INFO')
        assert result[0] == b'module_name'
        assert result[1] == b'datasketches'

    def test_sketch_info_returns_version(self):
        """SKETCH.INFO should return a version number"""
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.INFO')
        assert result[2] == b'version'
        assert isinstance(result[3], int)
        assert result[3] > 0

    def test_sketch_info_returns_algorithms(self):
        """SKETCH.INFO should return an algorithms list"""
        client = self.server.get_new_client()
        result = client.execute_command('SKETCH.INFO')
        assert result[4] == b'algorithms'
        assert isinstance(result[5], list)

    def test_sketch_info_wrong_arity(self):
        """SKETCH.INFO with extra arguments should return an error"""
        client = self.server.get_new_client()
        with pytest.raises(ResponseError) as e:
            client.execute_command('SKETCH.INFO', 'extra_arg')
        assert 'wrong number of arguments' in str(e.value).lower()
