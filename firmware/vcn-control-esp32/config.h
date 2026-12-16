// VCN Control — ajustes de hardware e de comportamento do firmware.
//
// NENHUM SEGREDO FICA NESTE ARQUIVO. A senha do Wi-Fi, a senha da conta do
// dispositivo e a senha da rede de configuração são digitadas no portal
// (rede VCN-Control-Setup, 192.168.4.1) e gravadas na memória NVS da placa.
// A URL e a chave publicável abaixo são públicas: são as mesmas de assets/app.js.
#pragma once

#define VCN_FIRMWARE_VERSAO "1.0.0"

// ---------------------------------------------------------------------------
// HARDWARE — valores lidos do firmware instalado hoje (backup de 17/11/2026):
// ESP32-D0WD-V3 (DevKit clássica), relé ABRIR no GPIO 13, relé FECHAR no
// GPIO 12, ambos ativos em nível baixo, LED no GPIO 2 e GPIO 4 alto no pulso.
// ---------------------------------------------------------------------------
// Mesmo número nos dois = um relé só (botoeira única que alterna o portão).
// ATENÇÃO: GPIO 12 é pino de boot (MTDI). Se o módulo do relé puxar esse pino
// para nível alto ao ligar, a placa pode não iniciar. Veja firmware/README.md.
#define VCN_PINO_RELE_ABRIR 13
#define VCN_PINO_RELE_FECHAR 12

// Módulos de relé comuns (com optoacoplador) acionam com nível BAIXO.
#define VCN_RELE_ATIVO_EM_NIVEL_BAIXO 1

// Saída que fica em nível ALTO durante o pulso (como no firmware atual). -1 desativa.
#define VCN_PINO_INDICADOR_PULSO 4

// LED de estado: aceso com o servidor respondendo (apaga 80 ms a cada 2 s
// como batimento), pisca a cada 0,5 s sem Wi-Fi, duas piscadas sem servidor,
// pisca rápido no portal de configuração. -1 desativa.
#define VCN_PINO_LED 2
#define VCN_LED_ATIVO_EM_NIVEL_BAIXO 0

// Botão que, segurado por 5 s com a placa já ligada, abre o portal de
// configuração. GPIO 0 é o botão BOOT da DevKit (não segure ao ligar: isso
// coloca a placa em modo de gravação). -1 desativa.
#define VCN_PINO_BOTAO_CONFIG 0

// ---------------------------------------------------------------------------
// SUPABASE — valores públicos (iguais aos de assets/app.js), editáveis no portal.
// ---------------------------------------------------------------------------
#define VCN_SUPABASE_URL_PADRAO "https://hbdfxvscxnjbfntlhkko.supabase.co"
#define VCN_SUPABASE_CHAVE_PUBLICA_PADRAO "sb_publishable_UNSze5dx3h5Vxf9Y8U3FYA_YJnkbl7T"
#define VCN_EMAIL_DISPOSITIVO_PADRAO "esp32@vcn.local"
#define VCN_CONFIGURACAO_ID "portao_principal"
#define VCN_AP_SSID_PADRAO "VCN-Control-Setup"

// ---------------------------------------------------------------------------
// TEMPOS (ms)
// ---------------------------------------------------------------------------
// Consulta da fila. Cada consulta autenticada também renova a presença
// "Arduino: Online" do app (validade de 5 s no servidor). A conexão HTTPS é
// mantida aberta entre consultas, então cada uma custa só uma ida e volta.
#define VCN_INTERVALO_FILA_MS 500UL
// Heartbeat: garante uma requisição autenticada pelo menos neste intervalo,
// mesmo quando a fila não é consultada (ex.: logo após um pulso).
#define VCN_INTERVALO_HEARTBEAT_MS 2000UL
// Leitura de configuração (pulso, pedido de modo Wi-Fi, SSID do portal).
#define VCN_INTERVALO_CONFIG_MS 10000UL
// Resumo no monitor serial (uptime, sinal, memória, contadores).
#define VCN_INTERVALO_LOG_MS 60000UL
// Intervalo mínimo entre dois pulsos seguidos, para o motor registrar cada um.
#define VCN_INTERVALO_MIN_PULSOS_MS 1000UL
// Pulso usado até a configuração do servidor ser lida.
#define VCN_PULSO_PADRAO_MS 400

// Recuo após falhas de rede/servidor: 1 s, 2 s, 4 s, até 8 s.
#define VCN_RECUO_BASE_MS 1000UL
#define VCN_RECUO_MAX_MS 8000UL
// Recuo após falha de login: 5 s, 10 s, 20 s, até 60 s (limites do Auth).
#define VCN_RECUO_LOGIN_BASE_MS 5000UL
#define VCN_RECUO_LOGIN_MAX_MS 60000UL

// Limites de uma requisição (somados ficam abaixo do watchdog).
#define VCN_HTTP_TIMEOUT_MS 5000
#define VCN_HTTP_CONEXAO_TIMEOUT_MS 5000
#define VCN_TLS_HANDSHAKE_TIMEOUT_S 10

// Sem Wi-Fi por este tempo após ligar: abre o portal por VCN_PORTAL_TIMEOUT_MS
// e depois reinicia para tentar de novo (útil quando o roteador mudou).
#define VCN_WIFI_FALHA_PORTAL_MS 180000UL
// Portal aberto sem salvar: reinicia e volta a operar com a configuração atual.
#define VCN_PORTAL_TIMEOUT_MS 600000UL
// Sem nenhuma resposta do servidor por este tempo: reinicia a placa.
#define VCN_SEM_SERVIDOR_REINICIA_MS 600000UL
// Watchdog de hardware: reinicia se o loop travar por este tempo.
#define VCN_WATCHDOG_S 30
