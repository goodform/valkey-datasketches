import pytest
import os
import logging
from valkeytests.valkey_test_case import ValkeyTestCase
from valkey import ResponseError

logging.basicConfig(level=logging.DEBUG)


class DataSketchesTestCase(ValkeyTestCase):
    """Base class for datasketches integration tests, single server with module loaded."""

    @pytest.fixture(autouse=True)
    def setup_test(self, setup):
        server_path = f"{os.path.dirname(os.path.realpath(__file__))}/.build/binaries/{os.environ['SERVER_VERSION']}/valkey-server"
        args = {'loadmodule': os.getenv('MODULE_PATH')}
        self.server, self.client = self.create_server(
            testdir=self.testdir, server_path=server_path, args=args)

    def teardown_method(self):
        if self.is_connected():
            self.client.execute_command("FLUSHALL SYNC")
        super(DataSketchesTestCase, self).teardown()

    def is_connected(self):
        try:
            self.client.ping()
            return True
        except:
            return False
