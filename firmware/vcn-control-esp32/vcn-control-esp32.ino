// VCN Control — firmware do ESP32 do portão.
//
// O que faz:
//   * Consulta a fila public.comandos_pendentes_validos no Supabase a cada 500 ms
//     por uma conexão HTTPS mantida aberta, e aciona o relé de abrir ou fechar.
//   * Cada comando é marcado como executado ANTES do pulso (no máximo uma vez):
//     se a marcação falhar, o relé não é acionado. Isso evita pulso duplo, que
//     num portão de botoeira inverteria o movimento.
//   * Aceita "reiniciar_esp32" pela mesma fila (exige a proposta de banco em
//     supabase/propostas/) e o pedido de modo Wi-Fi do painel (coluna
//     configuracoes.modo_config_wifi), que abre o portal de configuração.
//   * Heartbeat: toda consulta autenticada renova "Arduino: Online" no app;
//     o LED pisca o batimento, o monitor serial recebe um resumo por minuto e
//     dois watchdogs reiniciam a placa se o loop travar ou o servidor sumir.
//
// Segredos (senha do Wi-Fi e da conta do dispositivo) não ficam no código:
// são digitados no portal e gravados na NVS. Veja firmware/README.md.
//
// Requisitos: placa "ESP32 Dev Module" (core Arduino-ESP32 3.x) e a biblioteca
// ArduinoJson 7.x (Gerenciador de Bibliotecas).

#include <ArduinoJson.h>
#include <WiFi.h>
#include <esp_system.h>
#include <esp_task_wdt.h>

#include "armazenamento.h"
#include "config.h"
#include "hardware.h"
#include "portal.h"
#include "supabase.h"
#include "vcn_logica.h"

#if ARDUINOJSON_VERSION_MAJOR < 7
#error "Instale a ArduinoJson 7.x pelo Gerenciador de Bibliotecas."
#endif

static_assert(VCN_INTERVALO_FILA_MS <= VCN_INTERVALO_HEARTBEAT_MS,
              "A fila precisa ser consultada dentro do intervalo do heartbeat.");

static ConfigLocal cfg;
static Supabase supabase;

static uint32_t pulsoMs = VCN_PULSO_PADRAO_MS;
static bool manutencao = false;

// Agendamentos (millis()).
static uint32_t proximaFila = 0;
static uint32_t proximaConfig = 0;
static uint32_t proximoLogin = 0;
static uint32_t proximoLog = 0;

// Estado.
static bool wifiConectado = false;
static bool wifiJaConectou = false;
static uint32_t wifiSemConexaoDesde = 0;
static uint32_t ultimaFilaOkMs = 0;
static bool filaJaRespondeu = false;
static uint32_t ultimoPulsoMs = 0;
static uint8_t falhasRede = 0;
static uint8_t falhasLogin = 0;

// Contadores para o resumo do heartbeat.
static uint32_t totalPulsos = 0;
static uint32_t totalFalhas = 0;

static const char *motivoReinicio() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "energia ligada";
    case ESP_RST_SW: return "reinício pedido pelo firmware";
    case ESP_RST_PANIC: return "erro do programa";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT: return "watchdog";
    case ESP_RST_BROWNOUT: return "queda de tensão";
    case ESP_RST_EXT: return "pino de reset";
    default: return "outro";
  }
}

static void iniciarWatchdog() {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  esp_task_wdt_config_t c = {};
  c.timeout_ms = VCN_WATCHDOG_S * 1000;
  c.idle_core_mask = 0;
  c.trigger_panic = true;
  if (esp_task_wdt_reconfigure(&c) != ESP_OK) esp_task_wdt_init(&c);
#else
  esp_task_wdt_init(VCN_WATCHDOG_S, true);
#endif
  esp_task_wdt_add(nullptr);
}

static void reiniciar(const char *motivo) {
  Serial.printf("[VCN] Reiniciando: %s\n", motivo);
  Serial.flush();
  delay(200);
  ESP.restart();
}

static void conectarWifi() {
  WiFi.persistent(false);  // as credenciais ficam só no namespace "vcn"
  WiFi.setHostname("vcn-portao");
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.setSleep(false);  // sem economia de energia: responde mais rápido
  WiFi.begin(cfg.wifiSsid.c_str(), cfg.wifiSenha.c_str());
  wifiSemConexaoDesde = millis();
  Serial.printf("[VCN] Conectando ao Wi-Fi \"%s\"...\n", cfg.wifiSsid.c_str());
}

static void registrarFalhaRede(const char *onde) {
  ++totalFalhas;
  if (falhasRede < 10) ++falhasRede;
  Serial.printf("[VCN] Falha ao %s (tentativa %u).\n", onde, falhasRede);
}

// Falha = sem resposta do servidor ao confirmar; quem chama aplica o recuo.
static Resultado executarComando(const Comando &c) {
  if (c.acao == vcn::Acao::Desconhecida) return Resultado::Vazio;  // a consulta já filtra; nunca confirmar sem agir
  if (c.acao == vcn::Acao::Abrir || c.acao == vcn::Acao::Fechar) {
    // Dois pulsos colados podem ser lidos como um só pela central do portão.
    const uint32_t desde = millis() - ultimoPulsoMs;
    if (totalPulsos > 0 && desde < VCN_INTERVALO_MIN_PULSOS_MS) {
      delay(VCN_INTERVALO_MIN_PULSOS_MS - desde);
    }
  }

  const Resultado r = supabase.reivindicar(c);
  if (r == Resultado::NaoAutorizado) {
    supabase.invalidarSessao();
    return r;
  }
  if (r != Resultado::Ok) {
    Serial.printf("[VCN] Comando %s (%s) não acionado: %s.\n", c.id.c_str(), c.acaoTexto.c_str(),
                  r == Resultado::Falha ? "sem resposta do servidor" : "já confirmado ou vencido");
    return r;
  }

  switch (c.acao) {
    case vcn::Acao::Abrir:
    case vcn::Acao::Fechar:
      pulsarRele(c.acao, pulsoMs);
      ultimoPulsoMs = millis();
      ++totalPulsos;
      Serial.printf("[VCN] %s: pulso de %lu ms (comando %s).\n", c.acaoTexto.c_str(),
                    static_cast<unsigned long>(pulsoMs), c.id.c_str());
      break;
    case vcn::Acao::Reiniciar:
      reiniciar("pedido do painel");
      break;
    case vcn::Acao::Desconhecida:
      break;
  }
  return Resultado::Ok;
}

static void consultarFila(uint32_t agora) {
  Comando c;
  const Resultado r = supabase.proximoComando(c);
  if (r == Resultado::Ok || r == Resultado::Vazio) {
    falhasRede = 0;
    ultimaFilaOkMs = millis();
    filaJaRespondeu = true;
  }
  switch (r) {
    case Resultado::Ok:
      if (executarComando(c) == Resultado::Falha) {
        registrarFalhaRede("confirmar o comando");
        proximaFila = millis() + vcn::atrasoRecuoMs(falhasRede, VCN_RECUO_BASE_MS, VCN_RECUO_MAX_MS);
      } else {
        proximaFila = millis();  // pode haver outro comando na fila
      }
      break;
    case Resultado::Vazio:
      proximaFila = agora + VCN_INTERVALO_FILA_MS;
      break;
    case Resultado::NaoAutorizado:
      supabase.invalidarSessao();
      break;
    case Resultado::Falha:
      registrarFalhaRede("consultar a fila");
      proximaFila = millis() + vcn::atrasoRecuoMs(falhasRede, VCN_RECUO_BASE_MS, VCN_RECUO_MAX_MS);
      break;
  }
}

static void consultarConfig(uint32_t agora) {
  ConfigServidor s;
  const Resultado r = supabase.lerConfig(s);
  if (r == Resultado::NaoAutorizado) {
    supabase.invalidarSessao();
    return;
  }
  proximaConfig = agora + VCN_INTERVALO_CONFIG_MS;
  if (r != Resultado::Ok) {
    registrarFalhaRede("ler a configuração");
    return;
  }
  if (s.pulsoMs != pulsoMs) {
    Serial.printf("[VCN] Pulso configurado: %lu ms.\n", static_cast<unsigned long>(s.pulsoMs));
    pulsoMs = s.pulsoMs;
  }
  if (s.manutencao != manutencao) {
    // O banco já bloqueia pedidos de usuários comuns em manutenção e libera os
    // de administradores; a placa só registra, para não barrar o administrador.
    manutencao = s.manutencao;
    Serial.printf("[VCN] Modo manutenção %s.\n", manutencao ? "ligado" : "desligado");
  }
  if (s.apSsid != cfg.apSsid) {
    cfg.apSsid = s.apSsid;
    salvarApSsid(s.apSsid);
  }
  if (s.pedidoWifi) {
    // Confirma no banco antes de abrir o portal; sem isso a placa voltaria ao
    // portal a cada reinício.
    if (supabase.confirmarModoWifi() == Resultado::Ok) {
      Serial.println(F("[VCN] Modo Wi-Fi pedido pelo painel."));
      supabase.descartarConexao();
      executarPortal(cfg, MotivoPortal::PedidoDoApp);
    }
  }
}

static void registrarHeartbeat(uint32_t agora) {
  if (!vcn::momentoChegou(agora, proximoLog)) return;
  proximoLog = agora + VCN_INTERVALO_LOG_MS;
  Serial.printf("[VCN] ativo há %lu s | Wi-Fi %d dBm | memória livre %lu B | pulsos %lu | falhas %lu"
                " | última resposta há %lu ms\n",
                static_cast<unsigned long>(agora / 1000), WiFi.RSSI(),
                static_cast<unsigned long>(ESP.getFreeHeap()), static_cast<unsigned long>(totalPulsos),
                static_cast<unsigned long>(totalFalhas),
                static_cast<unsigned long>(agora - supabase.ultimoContatoMs()));
}

void setup() {
  iniciarHardware();  // relés em repouso antes de tudo
  Serial.begin(115200);
  delay(50);
  Serial.printf("\n[VCN] VCN Control firmware %s | motivo do início: %s\n", VCN_FIRMWARE_VERSAO,
                motivoReinicio());
  iniciarWatchdog();

  carregarConfig(cfg);
  if (!cfg.completa()) executarPortal(cfg, MotivoPortal::PrimeiraConfiguracao);

  conectarWifi();
  supabase.iniciar(&cfg);
}

void loop() {
  esp_task_wdt_reset();
  const uint32_t agora = millis();

  if (botaoConfigSegurado()) executarPortal(cfg, MotivoPortal::Botao);

  // 1. Wi-Fi
  if (WiFi.status() != WL_CONNECTED) {
    atualizarLed(vcn::EstadoLed::SemWifi);
    if (wifiConectado) {
      wifiConectado = false;
      wifiSemConexaoDesde = agora;
      supabase.descartarConexao();
      Serial.println(F("[VCN] Wi-Fi caiu; reconectando."));
    }
    if (!wifiJaConectou && vcn::prazoAtingido(agora, wifiSemConexaoDesde, VCN_WIFI_FALHA_PORTAL_MS)) {
      executarPortal(cfg, MotivoPortal::SemWifi);
    }
    if (wifiJaConectou && vcn::prazoAtingido(agora, wifiSemConexaoDesde, VCN_SEM_SERVIDOR_REINICIA_MS)) {
      reiniciar("sem Wi-Fi há 10 minutos");
    }
    delay(20);
    return;
  }
  if (!wifiConectado) {
    wifiConectado = true;
    wifiJaConectou = true;
    Serial.printf("[VCN] Wi-Fi conectado: %s, %d dBm.\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
  }

  // 2. Sessão
  if (supabase.precisaRenovar() && vcn::momentoChegou(agora, proximoLogin)) {
    const Resultado r = supabase.autenticar();
    if (r == Resultado::Ok) {
      if (falhasLogin > 0) Serial.println(F("[VCN] Sessão restabelecida."));
      falhasLogin = 0;
    } else {
      if (falhasLogin < 10) ++falhasLogin;
      ++totalFalhas;
      proximoLogin = millis() + vcn::atrasoRecuoMs(falhasLogin - 1, VCN_RECUO_LOGIN_BASE_MS,
                                                   VCN_RECUO_LOGIN_MAX_MS);
      Serial.println(r == Resultado::NaoAutorizado
                         ? F("[VCN] Login recusado: confira e-mail e senha da conta do dispositivo no portal.")
                         : F("[VCN] Servidor de login indisponível; nova tentativa em instantes."));
    }
  }

  if (supabase.sessaoValida()) {
    // 3. Configuração (antes da fila, para o primeiro pulso já usar o tempo certo)
    if (vcn::momentoChegou(agora, proximaConfig)) consultarConfig(agora);
    // 4. Fila de comandos — também é o heartbeat de presença.
    if (vcn::momentoChegou(millis(), proximaFila)) consultarFila(millis());
  }

  // 5. Estado e autocura
  const uint32_t depois = millis();
  const bool online = filaJaRespondeu && !vcn::prazoAtingido(depois, ultimaFilaOkMs, 5000);
  atualizarLed(online ? vcn::EstadoLed::Online : vcn::EstadoLed::SemServidor);
  registrarHeartbeat(depois);
  if (vcn::prazoAtingido(depois, supabase.ultimoContatoMs(), VCN_SEM_SERVIDOR_REINICIA_MS)) {
    reiniciar("sem resposta do servidor há 10 minutos");
  }
  delay(5);
}
