# Firmware do ESP32 — VCN Control

Fonte do firmware que aciona o portão a partir da fila do Supabase. Substitui o binário instalado hoje, que não tinha código-fonte no repositório, e mantém o mesmo hardware: relé de **abrir no GPIO 13**, relé de **fechar no GPIO 12** (ambos ativos em nível baixo), LED no GPIO 2 e GPIO 4 em nível alto durante o pulso. Esses valores vieram da leitura do firmware atual e ficam em `vcn-control-esp32/config.h`.

## Arquivos

| Arquivo | Responsabilidade |
| --- | --- |
| `vcn-control-esp32.ino` | Ciclo principal: Wi-Fi, sessão, configuração, fila, heartbeat e autocura |
| `config.h` | Pinos, tempos e valores públicos padrão. Nenhum segredo |
| `supabase.*` | Login, renovação da sessão e chamadas REST com HTTPS persistente |
| `portal.*` | Rede de configuração e página em 192.168.4.1 |
| `armazenamento.*` | Leitura e gravação da configuração local (NVS) |
| `hardware.*` | Relés, LED e botão BOOT |
| `vcn_logica.*` | Regras puras, testadas no computador por `npm test` |
| `ca_raizes.h` | Certificados raiz aceitos para o HTTPS do Supabase |

## Como funciona

**Fila.** A cada 500 ms a placa lê o comando válido mais antigo em `comandos_pendentes_validos`, limitado a `abrir`, `fechar` e `reiniciar_esp32`. A conexão HTTPS fica aberta entre as consultas, então cada uma custa só uma ida e volta ao servidor, sem refazer o TLS.

**No máximo um acionamento por comando.** Antes de pulsar, a placa marca o comando como executado com `PATCH ...&executado=eq.false`. Só aciona o relé se o banco devolver a linha confirmada e não expirada. Se a marcação falhar, o relé não é acionado e o pedido expira no app como qualquer pedido não atendido. O firmware anterior confirmava depois do pulso: uma confirmação perdida fazia o mesmo comando ser executado de novo, o que numa botoeira inverte o movimento. Com a ordem nova, o app mostra **Acionado ✓** cerca de 400 ms antes do fim do pulso.

**Pulso.** A duração vem de `configuracoes.tempo_pulso_ms` (100 a 2000 ms, lida a cada 10 s). Entre dois pulsos seguidos há pelo menos 1 s.

**Modo manutenção.** O banco já recusa pedidos de usuários comuns e aceita os de administradores. A placa só registra a mudança no monitor serial, para não barrar o administrador.

**Modo Wi-Fi.** Quando o painel liga `modo_config_wifi`, a placa primeiro devolve o valor para `false` no banco e depois abre a rede de configuração. Sem essa ordem, ela voltaria ao portal a cada reinício.

**Reinício.** O comando `reiniciar_esp32` é confirmado e só então a placa reinicia, então nunca entra em ciclo de reinícios. Hoje o banco recusa essa ação; veja [Liberar o reinício](#liberar-o-reinício).

**Heartbeat.**
- Cada consulta autenticada à fila renova o **Arduino: Online** do app (função `vcn_request_presence`, validade de 5 s). Com a fila a cada 500 ms, o intervalo máximo garantido em operação normal é de 2 s.
- O LED fica aceso com o servidor respondendo e apaga 80 ms a cada 2 s, como batimento. Sem Wi-Fi, pisca a cada 0,5 s, como no firmware anterior. Sem resposta do servidor, dá duas piscadas a cada 2 s. No portal, pisca rápido.
- O monitor serial recebe um resumo por minuto: tempo ligado, sinal do Wi-Fi, memória livre, pulsos, falhas e idade da última resposta.
- Há duas proteções de autocura. O watchdog de hardware reinicia a placa se o ciclo travar por 30 s. A placa também reinicia se passar 10 minutos sem nenhuma resposta do servidor ou sem Wi-Fi.
- O `User-Agent` `VCN-ESP32/<versão>` identifica a versão do firmware nos logs do Supabase.

## Segurança

- **Nenhum segredo no código.** A senha do Wi-Fi, a senha da conta `esp32@vcn.local` e a senha da rede de configuração são digitadas no portal e ficam na NVS da placa. A URL e a chave publicável em `config.h` são públicas, iguais às de `assets/app.js`. O teste `tests/firmware.test.cjs` falha se aparecer chave secreta, JWT, senha ou Wi-Fi fixo no firmware.
- **Certificados verificados.** A placa só aceita o servidor se o certificado vier de uma das raízes de `ca_raizes.h`: Let's Encrypt, Google Trust Services, SSL.com e Sectigo, as autoridades que a Cloudflare usa para o Supabase. Sem isso, quem controlasse a rede local poderia se passar pelo servidor, ler a senha do dispositivo e mandar abrir o portão. A raiz mais próxima do vencimento é a Certum, em 31/12/2029.
- **Portal protegido.** A rede de configuração usa WPA2. Na primeira vez, a senha é gerada pela placa (12 caracteres) e aparece só no monitor serial. Ela pode ser trocada no portal, em Avançado. A página nunca mostra senhas salvas e escapa os nomes de rede vindos do ar. O portal também recusa chaves `sb_secret_` e `service_role`.
- **Limite conhecido.** A NVS não é criptografada. Quem tiver a placa em mãos e ler a memória pode obter a senha do dispositivo. Essa conta, pelas regras do banco, só lê a fila, confirma pedidos e limpa o pedido de modo Wi-Fi. Ela não cria acionamentos.

## Gravar

1. No Arduino IDE 2, instale a placa **esp32 by Espressif** (core 3.x; a placa atual roda 3.3.8) e a biblioteca **ArduinoJson** 7.x.
2. Abra `firmware/vcn-control-esp32/vcn-control-esp32.ino` e escolha **ESP32 Dev Module**, partição padrão (4 MB).
3. Deixe **Erase All Flash Before Sketch Upload** desativado. Assim a placa aproveita o Wi-Fi já gravado pelo firmware anterior (namespace `wifi`).
4. Grave e abra o monitor serial a 115200.

## Primeiro uso

1. Sem a senha da conta do dispositivo salva, a placa abre o portal. O monitor serial mostra a rede (`VCN-Control-Setup`), a senha da rede e o endereço `http://192.168.4.1/`.
2. Conecte o celular nessa rede. A página abre sozinha ou pelo endereço acima.
3. Confira o Wi-Fi, digite a senha da conta `esp32@vcn.local` e salve. A placa reinicia e, em cerca de 30 s, o painel mostra **Arduino: Online**.

Para abrir o portal depois, use **Solicitar modo Wi-Fi** no painel ou segure o botão **BOOT** por 5 s com a placa já ligada. Não segure o BOOT ao ligar: isso coloca a placa em modo de gravação. Sem uso, o portal fecha em 10 minutos e a placa volta a operar com a configuração anterior. Se a placa não entrar no Wi-Fi em 3 minutos após ligar, ela abre o portal sozinha.

## Atenção ao GPIO 12

O GPIO 12 define a tensão da memória flash no instante em que a placa liga. Se o módulo do relé de fechar mantiver esse pino em nível alto nesse momento, a placa pode não iniciar (no log de boot aparece `boot:0x33`). O firmware não consegue evitar isso, porque a leitura acontece antes de ele rodar. As saídas são:

- **Recomendado:** mudar o fio do relé de fechar para o GPIO 27 e ajustar `VCN_PINO_RELE_FECHAR` em `config.h`.
- Fixar a tensão da flash em 3,3 V por eFuse (`espefuse.py set_flash_voltage 3.3V`). É irreversível; só faça conferindo o modelo exato do módulo.

## Liberar o reinício

1. Revise `supabase/propostas/20261216_reinicio_esp32.sql` e aplique no SQL Editor do Supabase. A proposta não é aplicada automaticamente.
2. Grave este firmware.
3. Habilite o botão **Reiniciar ESP32** no painel (hoje desativado em `index.html`).

A reversão está em `supabase/seguranca_opcional/07_reverter_reinicio_esp32.sql` e não apaga o histórico. As duas foram testadas em `npm run test:sql`.

## Plano de teste em bancada

Faça com o relé **desligado do portão**, ou com o portão em modo manual.

1. O monitor serial mostra `Wi-Fi conectado` e nenhum `Login recusado`.
2. O painel mostra **Arduino: Online**. Ao desligar a placa, passa a Offline em 5 a 7 s.
3. Ao tocar **Abrir**, o relé do GPIO 13 clica e o GPIO 4 acende. O app mostra **Acionado ✓**. **Fechar** aciona o GPIO 12.
4. Dois pedidos quase juntos, de dois celulares, geram dois pulsos separados por pelo menos 1 s.
5. **Solicitar modo Wi-Fi** faz a rede de configuração aparecer. Sem salvar nada, desligar e ligar a placa volta à operação normal.
6. Ao desligar o roteador por 1 minuto, o LED pisca a cada 0,5 s e a placa volta sozinha quando a rede retorna.
7. Só depois religue o relé ao portão e repita os passos 3 e 4.

Para voltar ao firmware anterior, regrave o backup completo da flash com `esptool.py write_flash 0x0 <arquivo>`.

## Ajustes

Os tempos ficam em `config.h`. `VCN_INTERVALO_FILA_MS` define o equilíbrio entre resposta e volume de tráfego. Com 500 ms são cerca de 180 mil consultas por dia ao Supabase, somando a leitura de configuração. Esse volume conta no limite de tráfego de saída do plano, então ao reduzir o intervalo confira o consumo no painel do Supabase.
