#pragma once

#include <QStringList>

// Commands that need no display, so scripts, agents and the bar widget can
// drive the monitor:
//
//   lumen status [--json]
//   lumen set <setting> <value> [--json]
//   lumen skill install    install the agent skill bundled in the binary
//
// Each exits 0 on success and 1 with the error on stderr. `lumen open`, or
// no command at all, opens the window instead.
namespace Cli {
bool handles(const QStringList &args);
int run(const QStringList &args);
}
