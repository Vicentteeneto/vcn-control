// Portal de configuração: rede Wi-Fi própria (WPA2) com página em 192.168.4.1
// para informar o Wi-Fi da casa e a conta do dispositivo.
#pragma once

#include "armazenamento.h"

enum class MotivoPortal { PrimeiraConfiguracao, PedidoDoApp, Botao, SemWifi };

// Abre a rede de configuração. Não retorna: reinicia a placa ao salvar ou,
// exceto na primeira configuração, quando o prazo VCN_PORTAL_TIMEOUT_MS acaba.
void executarPortal(ConfigLocal &cfg, MotivoPortal motivo);
