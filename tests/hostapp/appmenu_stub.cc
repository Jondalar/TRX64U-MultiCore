// The core's menu, which the host's native builds do not link: apphost.cc makes it for an application with screens only, and the host refuses such an application (T324 D7).
// The board links the real one with the base.
#include "apphost.h"
#include "menuctl.h"
#include "contrib.h"
#include "ops_glue.h"

// an application with screens is refused in the host (T324 D7), so apphost.cc's menu is never made: its symbols are answered here, as tests/loader/apphost_stubs.cc does
MenuCtl::MenuCtl(CoreCtx *c, MenuHost *) : fm_(c, FileMgr::Port()) { }
MenuCtl::~MenuCtl() { }
void MenuCtl::set_status(const char *, bool) { }
bool MenuCtl::follow_tick() { return false; }
void MenuCtl::app_start() { }
FileMgr::FileMgr(CoreCtx *, const Port &) { }
FileMgr::~FileMgr() { }
int contrib_merge(const CoreDesc *, const Skeleton *, const Overrides *, const Contributor *, int, const OpRegistry *, CoreDesc *, MenuMerge *) { return 0; }
void ops_ask_list(CoreCtx *, const char *, int, const char *, const char *) { }
