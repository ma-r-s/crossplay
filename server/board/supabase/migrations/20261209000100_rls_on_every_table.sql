-- Card #827. Supabase's security advisor (issues as of 2026-12-06) found
-- public tables with row-level security off: board_migrations, pulse_pending
-- and relwatch_http. Supabase grants anon every privilege on a new public
-- table, and the site serves the anon key on purpose
-- (site/api/board-config.js), so anyone could read, edit or empty them.
-- Emptying board_migrations would make migrate.sh replay every migration
-- against live data.
--
-- Row-level security with no policy refuses anon and authenticated outright.
-- Everything that uses these tables keeps working: pg_cron runs as postgres,
-- which owns them (an owner is not subject to RLS unless it is forced), the
-- pulse and release-watch functions are security definer owned by postgres,
-- and board.py uses service_role, which has BYPASSRLS. The grants go too, so
-- a later policy cannot reopen them by accident.
--
-- board_migrations is created by migrate.sh rather than by a migration, so a
-- postgres that never ran migrate.sh (host-tests/relwatch) does not have it.
do $$
declare
  t text;
begin
  foreach t in array array['board_migrations', 'pulse_pending', 'relwatch_http'] loop
    if to_regclass('public.' || t) is not null then
      execute format('alter table public.%I enable row level security', t);
      execute format('revoke all on public.%I from anon, authenticated', t);
    end if;
  end loop;
end $$;
