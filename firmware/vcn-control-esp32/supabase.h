// Cliente mínimo do Supabase (Auth + PostgREST) com conexão HTTPS persistente.
// Contrato usado (o mesmo validado em tests/run_sql_tests.py):
//   POST  /auth/v1/token?grant_type=password|refresh_token
//   GET   /rest/v1/comandos_pendentes_validos  (fila, mais antigo primeiro)
//   PATCH /rest/v1/comandos?id=eq.<uuid>&executado=eq.false  {"executado":true}
//   GET   /rest/v1/configuracoes?id=eq.portao_principal
//   PATCH /rest/v1/configuracoes?...&modo_config_wifi=eq.true {"modo_config_wifi":false}
#pragma once

#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

#include "armazenamento.h"
#include "vcn_logica.h"

enum class Resultado { Ok, Vazio, NaoAutorizado, Falha };

struct Comando {
  String id;
  String acaoTexto;
  vcn::Acao acao = vcn::Acao::Desconhecida;
};

struct ConfigServidor {
  uint32_t pulsoMs = 0;
  bool manutencao = false;
  bool pedidoWifi = false;
  String apSsid;
  String nome;
};

class Supabase {
 public:
  void iniciar(const ConfigLocal *cfg);

  // Sessão do Auth: renova pelo refresh token e, se ele não servir, entra com a senha.
  Resultado autenticar();
  bool sessaoValida() const;
  bool precisaRenovar() const;
  void invalidarSessao();

  // Comando válido mais antigo que este firmware sabe executar. Vazio = fila vazia.
  Resultado proximoComando(Comando &saida);
  // Marca o comando como executado ANTES de agir. Ok = esta placa ficou com ele;
  // qualquer outro resultado = não acionar (já confirmado, vencido ou incerto).
  Resultado reivindicar(const Comando &comando);

  Resultado lerConfig(ConfigServidor &saida);
  // Limpa o pedido de modo Wi-Fi no banco. Ok = pedido existia e foi confirmado.
  Resultado confirmarModoWifi();

  // Fecha a conexão TLS (Wi-Fi caiu ou erro de transporte).
  void descartarConexao();
  // millis() da última resposta HTTP recebida do servidor (qualquer status).
  uint32_t ultimoContatoMs() const { return ultimoContatoMs_; }

 private:
  struct Resposta {
    int status = -1;
    String corpo;
  };
  Resposta requisitar(const char *metodo, const String &caminho, const String &corpo,
                      bool autenticado, const char *prefer);
  Resposta requisitarGet(const String &caminho);
  bool lerSessao(const String &corpo);
  Resultado comandoJaExecutado(const Comando &comando);

  const ConfigLocal *cfg_ = nullptr;
  WiFiClientSecure tls_;
  HTTPClient http_;
  String accessToken_;
  String refreshToken_;
  uint32_t sessaoObtidaMs_ = 0;
  uint32_t sessaoValidadeMs_ = 0;
  uint32_t sessaoRenovarMs_ = 0;
  uint32_t ultimoContatoMs_ = 0;
};
