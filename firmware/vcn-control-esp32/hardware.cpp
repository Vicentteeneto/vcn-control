#include "hardware.h"

#include <driver/gpio.h>

#include "config.h"

namespace {

const int NIVEL_RELE_ATIVO = VCN_RELE_ATIVO_EM_NIVEL_BAIXO ? 0 : 1;
const int NIVEL_RELE_REPOUSO = VCN_RELE_ATIVO_EM_NIVEL_BAIXO ? 1 : 0;

// Nível definido ANTES de ligar a saída: o pino nunca passa pelo nível ativo.
// Usa o driver do ESP-IDF porque o digitalWrite() do core 3.x ignora pinos
// que ainda não passaram por pinMode(). gpio_config() também tira os GPIO 12
// e 13 da função JTAG de fábrica.
void saidaSegura(int pino, int nivel) {
  if (pino < 0) return;
  const gpio_num_t g = static_cast<gpio_num_t>(pino);
  gpio_set_level(g, nivel);
  gpio_config_t c = {};
  c.pin_bit_mask = 1ULL << pino;
  c.mode = GPIO_MODE_OUTPUT;
  c.pull_up_en = GPIO_PULLUP_DISABLE;
  c.pull_down_en = GPIO_PULLDOWN_DISABLE;
  c.intr_type = GPIO_INTR_DISABLE;
  gpio_config(&c);
  gpio_set_level(g, nivel);
}

void escrever(int pino, int nivel) {
  if (pino >= 0) gpio_set_level(static_cast<gpio_num_t>(pino), nivel);
}

int pinoDaAcao(vcn::Acao acao) {
  if (acao == vcn::Acao::Abrir) return VCN_PINO_RELE_ABRIR;
  if (acao == vcn::Acao::Fechar) return VCN_PINO_RELE_FECHAR;
  return -1;
}

}  // namespace

void iniciarHardware() {
  saidaSegura(VCN_PINO_RELE_ABRIR, NIVEL_RELE_REPOUSO);
  saidaSegura(VCN_PINO_RELE_FECHAR, NIVEL_RELE_REPOUSO);
  saidaSegura(VCN_PINO_INDICADOR_PULSO, 0);
  saidaSegura(VCN_PINO_LED, VCN_LED_ATIVO_EM_NIVEL_BAIXO ? 1 : 0);
#if VCN_PINO_BOTAO_CONFIG >= 0
  pinMode(VCN_PINO_BOTAO_CONFIG, INPUT_PULLUP);
#endif
}

void pulsarRele(vcn::Acao acao, uint32_t duracaoMs) {
  const int pino = pinoDaAcao(acao);
  if (pino < 0) return;
  duracaoMs = vcn::limitarPulsoMs(static_cast<long>(duracaoMs), VCN_PULSO_PADRAO_MS);
  escrever(VCN_PINO_INDICADOR_PULSO, 1);
  escrever(pino, NIVEL_RELE_ATIVO);
  delay(duracaoMs);
  escrever(pino, NIVEL_RELE_REPOUSO);
  escrever(VCN_PINO_INDICADOR_PULSO, 0);
}

void atualizarLed(vcn::EstadoLed estado) {
#if VCN_PINO_LED >= 0
  const bool aceso = vcn::ledAceso(estado, millis());
  escrever(VCN_PINO_LED, (aceso != (VCN_LED_ATIVO_EM_NIVEL_BAIXO != 0)) ? 1 : 0);
#else
  (void)estado;
#endif
}

bool botaoConfigSegurado() {
#if VCN_PINO_BOTAO_CONFIG >= 0
  // Não bloqueia: acompanha o tempo em que o botão segue pressionado.
  static bool pressionado = false;
  static uint32_t desde = 0;
  if (digitalRead(VCN_PINO_BOTAO_CONFIG) != LOW) {
    pressionado = false;
    return false;
  }
  const uint32_t agora = millis();
  if (!pressionado) {
    pressionado = true;
    desde = agora;
  }
  return vcn::prazoAtingido(agora, desde, 5000);
#else
  return false;
#endif
}
