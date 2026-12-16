// Relés, LED de estado e botão de configuração.
#pragma once

#include <Arduino.h>

#include "vcn_logica.h"

// Primeira chamada do setup(): coloca os relés em repouso antes de qualquer
// outra coisa, para um reinício nunca gerar pulso.
void iniciarHardware();

// Pulso bloqueante no relé da ação (100–2000 ms). Sempre devolve o relé ao repouso.
void pulsarRele(vcn::Acao acao, uint32_t duracaoMs);

// Atualiza o LED conforme o estado; chamar a cada volta do loop.
void atualizarLed(vcn::EstadoLed estado);

// Botão de configuração (BOOT) segurado por 5 s, a qualquer momento.
// Chamar a cada volta do loop; não bloqueia.
bool botaoConfigSegurado();
