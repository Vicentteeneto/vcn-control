-- Reverte supabase/propostas/20261216_reinicio_esp32.sql.
-- Não apaga histórico: pedidos de reinício já gravados continuam na tabela.
-- A constraint volta como NOT VALID, valendo só para linhas novas.
begin;
set local lock_timeout = '3s';
alter table public.comandos drop constraint if exists comandos_acao_check;
alter table public.comandos add constraint comandos_acao_check
  check (acao in ('abrir', 'fechar')) not valid;

drop policy if exists vcn_device_comandos_select on public.comandos;
create policy vcn_device_comandos_select on public.comandos for select to authenticated
using ((select private.vcn_device_config()) is not null and acao in ('abrir','fechar')
  and coalesce(expira_em,criado_em+interval '30 seconds') > now()-interval '1 minute');
drop policy if exists vcn_device_comandos_update on public.comandos;
create policy vcn_device_comandos_update on public.comandos for update to authenticated
using ((select private.vcn_device_config()) is not null and executado=false and expirado=false
  and acao in ('abrir','fechar') and coalesce(expira_em,criado_em+interval '30 seconds') >= now())
with check ((select private.vcn_device_config()) is not null and executado=true and expirado=false and acao in ('abrir','fechar'));
commit;
