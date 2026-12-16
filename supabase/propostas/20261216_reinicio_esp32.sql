-- PROPOSTA — NÃO APLICADA. Fica fora de supabase/migrations/ de propósito,
-- para nenhuma ferramenta aplicá-la sozinha. Revise antes de rodar no Supabase.
--
-- Libera a ação reiniciar_esp32 de ponta a ponta:
--   * a constraint comandos_acao_check passa a aceitar reiniciar_esp32;
--   * a conta do dispositivo passa a ver e confirmar esse comando na fila.
-- Quem pode pedir o reinício não muda: a policy comandos_insert_aprovado já
-- permite reiniciar_esp32 somente a administradores humanos.
-- Não altera linhas existentes, usuários, senhas, configurações ou o pulso.
-- Reversão: supabase/seguranca_opcional/07_reverter_reinicio_esp32.sql
begin;
set local lock_timeout = '3s';

do $guard$
declare def text;
begin
  select pg_get_constraintdef(oid) into def from pg_constraint
  where conrelid = 'public.comandos'::regclass and conname = 'comandos_acao_check';
  def := replace(coalesce(def, ''), ' NOT VALID', '');
  if def not in (
    'CHECK ((acao = ANY (ARRAY[''abrir''::text, ''fechar''::text])))',
    'CHECK ((acao = ANY (ARRAY[''abrir''::text, ''fechar''::text, ''reiniciar_esp32''::text])))') then
    raise exception 'comandos_acao_check diferente do esperado (%): revise antes de aplicar', def;
  end if;
  if to_regprocedure('private.vcn_device_config()') is null then
    raise exception 'Aplique antes 20261105225941_identidade_restrita_esp32.sql';
  end if;
end $guard$;

alter table public.comandos drop constraint comandos_acao_check;
alter table public.comandos add constraint comandos_acao_check
  check (acao in ('abrir', 'fechar', 'reiniciar_esp32'));

-- Mesmas regras de prazo da fila e da confirmação única; só a lista de ações cresce.
drop policy if exists vcn_device_comandos_select on public.comandos;
create policy vcn_device_comandos_select on public.comandos for select to authenticated
using ((select private.vcn_device_config()) is not null
  and acao in ('abrir', 'fechar', 'reiniciar_esp32')
  and coalesce(expira_em, criado_em + interval '30 seconds') > now() - interval '1 minute');
drop policy if exists vcn_device_comandos_update on public.comandos;
create policy vcn_device_comandos_update on public.comandos for update to authenticated
using ((select private.vcn_device_config()) is not null and executado = false and expirado = false
  and acao in ('abrir', 'fechar', 'reiniciar_esp32')
  and coalesce(expira_em, criado_em + interval '30 seconds') >= now())
with check ((select private.vcn_device_config()) is not null and executado = true and expirado = false
  and acao in ('abrir', 'fechar', 'reiniciar_esp32'));
commit;
