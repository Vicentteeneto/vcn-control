# VCN Control — v26

Aplicativo web instalável (PWA estático) para abrir e fechar o portão pelo ESP32, com backend no Supabase. O ESP32 consulta a fila de comandos por GET/PATCH autenticados com a conta `esp32@vcn.local`. O firmware instalado foi preservado em todas as versões.

## Estado atual

- Pedidos de **Abrir/Fechar** com UUID próprio, sem reenvio automático, bloqueio enquanto houver resultado incerto e restauração do pedido pendente ao recarregar a página.
- Confirmação acompanhada logo após o aceite do servidor, com intervalos de 250, 500 e 1000 ms e sem requisições sobrepostas.
- Indicador **Arduino: Online/Offline** contínuo, derivado das consultas que o ESP32 já faz ao servidor. A perda de comunicação aparece em cerca de 5 a 7 segundos.
- Retorno imediato no botão tocado: "Enviando…", "Aguardando portão…" e **Acionado ✓** quando o ESP32 confirma a execução.
- Conta do ESP32 em seção própria, **Dispositivos**, sem o botão **Revogar**, para não desligar o portão por engano. Se estiver desativada, o cartão oferece **Reativar**.
- Faixa fixa na área segura do topo, para o conteúdo não passar por baixo do relógio no iPhone.
- Arquivos de navegador com hash e cache isolado do aplicativo, sem apagar caches de outros projetos.

## Notas de versão

| Versão | Arquivo | Assunto |
| --- | --- | --- |
| v21 | [PUBLICACAO_V21.md](PUBLICACAO_V21.md) | Revisão local, identidade restrita do ESP32 e limites da validação |
| v22 | [PUBLICACAO_V22.md](PUBLICACAO_V22.md) | Abertura mais rápida, fila indexada e consultas de permissão otimizadas |
| v23 | [PUBLICACAO_V23.md](PUBLICACAO_V23.md) | Presença após a confirmação de um pedido |
| v24 | [PUBLICACAO_V24.md](PUBLICACAO_V24.md) | Online/Offline contínuo pelas consultas do ESP32 |
| v25 | [PUBLICACAO_V25.md](PUBLICACAO_V25.md) | Retorno imediato ao acionar |
| v26 | [PUBLICACAO_V26.md](PUBLICACAO_V26.md) | Dispositivo protegido no painel e topo no iPhone |

## Banco: migrações

As notas de cada versão registram a aplicação no servidor. Não execute migrações antigas de novo no servidor existente.

| Arquivo em `supabase/migrations/` | Versão | O que faz |
| --- | --- | --- |
| `20260928172007_seguranca_regras_acesso_manutencao.sql` | anterior à v21 | Regras de acesso e gatilhos. Mantida como histórico. |
| `20260929_remove_leitura_anonima_comandos_pendentes.sql` | anterior à v21 | Remove a leitura de comandos pendentes por visitantes sem login. |
| `20261105225837_compatibilidade_e_validacao_vcn.sql` | v21 | Acrescenta `wifi_setup_ssid` esperado pelo firmware, valida configurações e faz o servidor definir os estados iniciais dos pedidos. |
| `20261105225941_identidade_restrita_esp32.sql` | v21 | Separa a identidade do equipamento da administração humana, mantendo os GET/PATCH do firmware. |
| `20261105232215_fila_esp32_indexada.sql` | v22 | Faz a fila do ESP32 usar o índice parcial de pendências. |
| `20261105232436_consultas_permissao_otimizadas.sql` | v22 | Calcula identidade e papel uma vez por consulta, sem mudar permissões. |
| `20261106224300_presenca_consultas_esp32.sql` | v24 | Marcador efêmero de presença renovado pelas consultas do ESP32, sem gravar linhas. |

As reversões ficam em `supabase/seguranca_opcional/` (`03` a `06`). Elas não são migrações automáticas e só devem ser usadas para desfazer a etapa correspondente. Nenhum script limpa histórico ou altera senhas.

## Verificação local

Requisitos: Node.js e, para o teste SQL, PostgreSQL local com `psql`, `initdb` e `pg_ctl`. Não há bibliotecas npm adicionais.

```sh
npm test
npm run test:sql
```

Na v26 passaram 48 testes JavaScript e 36 verificações em PostgreSQL descartável. O teste SQL cria um banco temporário isolado com dados fictícios e o encerra ao terminar. Não usa o Supabase. Para usar uma pasta específica de testes, defina `VCN_TEST_WORK_DIR` para um diretório de trabalho local.

## Edição e publicação

Edite somente `assets/app.js` e `assets/control.js`. O comando `npm run build` (também executado antes de `npm test`) gera as cópias com hash, atualiza os scripts em `index.html` e a lista de arquivos do `service-worker.js`. O HTML aponta para essas cópias para manter a versão do código coerente com o cache.

O build não apaga cópias com hash de versões anteriores. Depois de publicar, as que não aparecem mais em `index.html` nem em `service-worker.js` podem ser removidas.

A prévia deve ser servida por HTTP local, a partir desta pasta, sem incluir a pasta superior que contém o backup da memória do ESP32.

## Limites conhecidos

- O fonte `.ino` do firmware não está no repositório. O ESP32 não foi regravado nem acionado nos testes.
- Não há heartbeat no firmware. Online/Offline representa a comunicação da placa com o serviço do VCN, não a posição física do portão.
- O intervalo entre o toque e o movimento do portão (cerca de 1 a 3 segundos) é dominado pela frequência de consulta do firmware. Reduzi-lo exige atualizar o firmware.
- **Reiniciar ESP32** fica desativado até o banco aceitar a ação `reiniciar_esp32`. Ela e `config_wifi` só terão efeito quando o firmware reconhecer essas ações.
- A faixa da área segura no topo depende do iPhone e deve ser conferida no aparelho.
- O site é estático: a sessão usa o armazenamento do navegador, sem servidor de cookies HTTP-only.
- O pacote não contém backup de flash, senhas do equipamento ou chaves secretas.
