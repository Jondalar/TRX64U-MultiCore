#!/usr/bin/env python3
"""T360 D8: the host's web page as one document in the application.

    host/web/build.py            write host/app/lib/webui_pkg.inc
    host/web/build.py --check    read the .inc and compare it with the sources (what lint runs); exit 1 on a difference

Here is only what the host's page has of its own: the view (app.js) and its helpers (pages.js). The document, the look, the font, the client of the UI service and the generator are the SDK's,
shared with the page of a running core (uicore/web/, T377): one design, one source, two pages.
"""
import importlib.util
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location("webpage_build", os.path.join(HERE, "..", "..", "uicore", "web", "build.py"))
web = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(web)

HOST = web.Page("host", [os.path.join(HERE, "pages.js"), os.path.join(HERE, "app.js")], os.path.join(HERE, "..", "app", "lib", "webui_pkg.inc"), "TRX64 MultiCore host",
                "TRX64 MultiCore host: the facts as JSON are at /v1/status; files are on the board's FTP port 21.", "host/web/build.py")

if __name__ == "__main__":
    sys.exit(web.main(sys.argv[1:], HOST))
