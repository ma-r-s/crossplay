#!/bin/bash
# Every table the board puts in the public schema has row-level security.
#
# Supabase grants anon every privilege on a new public table, and the site
# serves the anon key on purpose (site/api/board-config.js). A table created
# without `enable row level security` is therefore readable, editable and
# deletable by anyone who opens the site. Three were, for three months, until
# Supabase's advisor said so (card #827): board_migrations, pulse_pending and
# relwatch_http. Nothing failed; nothing would have.
#
# Read statically from the migrations, so it runs without a database: each
# table a migration creates (and board_migrations, which migrate.sh creates)
# must be named in an `enable row level security`, in an ALTER of its own or
# in the array the card #827 migration loops over.
#
#   host-tests/boardrls/run.sh
set -uo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"

python3 - "$ROOT" <<'PY'
import glob
import os
import re
import sys

root = sys.argv[1]
mig = os.path.join(root, "server/board/supabase/migrations")
files = sorted(glob.glob(os.path.join(mig, "*.sql")))
checks = 0
failed = 0


def check(ok, label, detail=""):
    global checks, failed
    checks += 1
    if not ok:
        failed += 1
        print(f"FAIL boardrls  {label}{detail}")


check(len(files) > 0, "found the board's migrations", f" (none under {mig})")

created, dropped, secured = set(), set(), set()
for f in files:
    sql = re.sub(r"--[^\n]*", "", open(f).read()).lower()
    for m in re.finditer(r"create table (?:if not exists )?(?:public\.)?\"?([a-z_0-9]+)", sql):
        created.add(m.group(1))
    for m in re.finditer(r"drop table (?:if exists )?(?:public\.)?\"?([a-z_0-9]+)", sql):
        dropped.add(m.group(1))
    for m in re.finditer(r"alter table (?:if exists )?(?:only )?(?:public\.)?\"?([a-z_0-9]+)\"?\s+enable row level security", sql):
        secured.add(m.group(1))
    # The card #827 migration names its tables in an array and loops.
    if "enable row level security" in sql:
        for arr in re.findall(r"array\[([^\]]*)\]", sql):
            secured.update(re.findall(r"'([a-z_0-9]+)'", arr))

migrate = open(os.path.join(root, "server/board/migrate.sh")).read()
if "board_migrations" in migrate:
    created.add("board_migrations")

live = sorted(created - dropped)
check(len(live) >= 10, "read the board's tables", f" (only {live})")
open_tables = [t for t in live if t not in secured]
check(not open_tables, "every public table has row-level security enabled",
      ": " + ", ".join(open_tables) if open_tables else "")

print(f"{checks} checks, {failed} failed")
sys.exit(1 if failed else 0)
PY
