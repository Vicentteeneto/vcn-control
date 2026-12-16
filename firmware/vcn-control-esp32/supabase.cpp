#include "supabase.h"

#include <ArduinoJson.h>
#include <esp_task_wdt.h>

#include "ca_raizes.h"
#include "config.h"

namespace {

const char *const USER_AGENT = "VCN-ESP32/" VCN_FIRMWARE_VERSAO;
const char *const PREFER_RETORNO = "return=representation";

const char *const CAMINHO_FILA =
    "/rest/v1/comandos_pendentes_validos?select=id,acao"
    "&acao=in.(abrir,fechar,reiniciar_esp32)&order=criado_em.asc&limit=1";
const char *const CAMINHO_CONFIG =
    "/rest/v1/configuracoes?id=eq." VCN_CONFIGURACAO_ID
    "&select=tempo_pulso_ms,modo_manutencao,modo_config_wifi,wifi_setup_ssid,nome_dispositivo";
const char *const CAMINHO_CONFIRMAR_WIFI =
    "/rest/v1/configuracoes?id=eq." VCN_CONFIGURACAO_ID
    "&modo_config_wifi=eq.true&select=modo_config_wifi";

Resultado porStatus(int status) {
  if (status == 401) return Resultado::NaoAutorizado;
  return Resultado::Falha;
}

}  // namespace

void Supabase::iniciar(const ConfigLocal *cfg) {
  cfg_ = cfg;
  tls_.setCACert(VCN_CA_RAIZES);
  tls_.setHandshakeTimeout(VCN_TLS_HANDSHAKE_TIMEOUT_S);
  http_.setReuse(true);
  ultimoContatoMs_ = millis();
}

void Supabase::descartarConexao() {
  http_.end();
  tls_.stop();
}

Supabase::Resposta Supabase::requisitar(const char *metodo, const String &caminho,
                                        const String &corpo, bool autenticado,
                                        const char *prefer) {
  Resposta r;
  if (cfg_ == nullptr) return r;
  // Cada requisição tem limite próprio (conexão + TLS + leitura < watchdog).
  esp_task_wdt_reset();
  if (!http_.begin(tls_, cfg_->supabaseUrl + caminho)) {
    descartarConexao();
    return r;
  }
  http_.setReuse(true);
  http_.setTimeout(VCN_HTTP_TIMEOUT_MS);
  http_.setConnectTimeout(VCN_HTTP_CONEXAO_TIMEOUT_MS);
  http_.setUserAgent(USER_AGENT);
  http_.addHeader("apikey", cfg_->chavePublica);
  http_.addHeader("Accept", "application/json");
  if (autenticado) http_.addHeader("Authorization", "Bearer " + accessToken_);
  if (corpo.length() > 0) http_.addHeader("Content-Type", "application/json");
  if (prefer != nullptr) http_.addHeader("Prefer", prefer);

  r.status = http_.sendRequest(metodo, corpo);
  if (r.status > 0) {
    r.corpo = http_.getString();
    ultimoContatoMs_ = millis();
    http_.end();  // mantém o TLS aberto para a próxima requisição
  } else {
    descartarConexao();
  }
  return r;
}

Supabase::Resposta Supabase::requisitarGet(const String &caminho) {
  Resposta r = requisitar("GET", caminho, String(), true, nullptr);
  // Conexão reaproveitada pode ter sido fechada pelo servidor: tenta uma vez
  // em conexão nova. Só para GET, que não altera nada.
  if (r.status <= 0) r = requisitar("GET", caminho, String(), true, nullptr);
  return r;
}

bool Supabase::lerSessao(const String &corpo) {
  JsonDocument doc;
  if (deserializeJson(doc, corpo)) return false;
  const char *access = doc["access_token"] | "";
  const char *refresh = doc["refresh_token"] | "";
  const long expiraEm = doc["expires_in"] | 3600L;
  if (access[0] == '\0' || refresh[0] == '\0') return false;
  accessToken_ = access;
  refreshToken_ = refresh;
  sessaoObtidaMs_ = millis();
  sessaoRenovarMs_ = vcn::renovarSessaoEmMs(expiraEm);
  // Considera vencida 60 s antes, para nunca enviar token no limite.
  sessaoValidadeMs_ = expiraEm > 120 ? static_cast<uint32_t>(expiraEm - 60) * 1000UL : 60000UL;
  return true;
}

Resultado Supabase::autenticar() {
  if (refreshToken_.length() > 0) {
    JsonDocument body;
    body["refresh_token"] = refreshToken_;
    String corpo;
    serializeJson(body, corpo);
    Resposta r = requisitar("POST", "/auth/v1/token?grant_type=refresh_token", corpo, false, nullptr);
    if (r.status == 200 && lerSessao(r.corpo)) return Resultado::Ok;
    // Sem resposta ou erro do servidor: guarda o refresh token para tentar de novo.
    if (r.status <= 0 || r.status == 429 || r.status >= 500) return Resultado::Falha;
    refreshToken_ = "";  // recusado: segue para o login com senha
  }

  JsonDocument body;
  body["email"] = cfg_->email;
  body["password"] = cfg_->senhaDispositivo;
  String corpo;
  serializeJson(body, corpo);
  Resposta r = requisitar("POST", "/auth/v1/token?grant_type=password", corpo, false, nullptr);
  corpo = "";  // não deixa a senha esquecida na RAM além do necessário
  if (r.status == 200 && lerSessao(r.corpo)) return Resultado::Ok;
  if (r.status == 400 || r.status == 401 || r.status == 403) return Resultado::NaoAutorizado;
  return Resultado::Falha;
}

bool Supabase::sessaoValida() const {
  return accessToken_.length() > 0 &&
         !vcn::prazoAtingido(millis(), sessaoObtidaMs_, sessaoValidadeMs_);
}

bool Supabase::precisaRenovar() const {
  return accessToken_.length() == 0 ||
         vcn::prazoAtingido(millis(), sessaoObtidaMs_, sessaoRenovarMs_);
}

void Supabase::invalidarSessao() { accessToken_ = ""; }

Resultado Supabase::proximoComando(Comando &saida) {
  Resposta r = requisitarGet(CAMINHO_FILA);
  if (r.status != 200) return porStatus(r.status);
  JsonDocument doc;
  if (deserializeJson(doc, r.corpo)) return Resultado::Falha;
  JsonArray lista = doc.as<JsonArray>();
  if (lista.isNull()) return Resultado::Falha;
  if (lista.size() == 0) return Resultado::Vazio;
  const char *id = lista[0]["id"] | "";
  const char *acao = lista[0]["acao"] | "";
  if (!vcn::uuidValido(id)) return Resultado::Falha;
  saida.id = id;
  saida.acaoTexto = acao;
  saida.acao = vcn::classificarAcao(acao);
  return Resultado::Ok;
}

Resultado Supabase::comandoJaExecutado(const Comando &comando) {
  Resposta r = requisitarGet("/rest/v1/comandos?id=eq." + comando.id + "&select=executado");
  if (r.status != 200) return porStatus(r.status);
  JsonDocument doc;
  if (deserializeJson(doc, r.corpo)) return Resultado::Falha;
  JsonArray lista = doc.as<JsonArray>();
  if (lista.isNull() || lista.size() != 1) return Resultado::Vazio;
  return (lista[0]["executado"] | false) ? Resultado::Ok : Resultado::Vazio;
}

Resultado Supabase::reivindicar(const Comando &comando) {
  const std::string caminho = vcn::caminhoConfirmacao(comando.id.c_str());
  if (caminho.empty()) return Resultado::Falha;
  Resposta r = requisitar("PATCH", caminho.c_str(), "{\"executado\":true}", true, PREFER_RETORNO);
  if (r.status <= 0) {
    // Sem resposta: o PATCH pode ou não ter chegado. Só esta placa confirma
    // comandos, e ele estava pendente há instantes; então, se agora consta
    // executado, foi a nossa confirmação que chegou.
    return comandoJaExecutado(comando);
  }
  if (r.status != 200) return porStatus(r.status);
  JsonDocument doc;
  if (deserializeJson(doc, r.corpo)) return Resultado::Falha;
  JsonArray lista = doc.as<JsonArray>();
  if (lista.isNull() || lista.size() != 1) return Resultado::Vazio;  // outro confirmou ou venceu
  // O gatilho do banco transforma confirmação tardia em expirado=true.
  const bool executado = lista[0]["executado"] | false;
  const bool expirado = lista[0]["expirado"] | false;
  return (executado && !expirado) ? Resultado::Ok : Resultado::Vazio;
}

Resultado Supabase::lerConfig(ConfigServidor &saida) {
  Resposta r = requisitarGet(CAMINHO_CONFIG);
  if (r.status != 200) return porStatus(r.status);
  JsonDocument doc;
  if (deserializeJson(doc, r.corpo)) return Resultado::Falha;
  JsonArray lista = doc.as<JsonArray>();
  if (lista.isNull() || lista.size() != 1) return Resultado::Falha;
  JsonObject c = lista[0].as<JsonObject>();
  saida.pulsoMs = vcn::limitarPulsoMs(c["tempo_pulso_ms"] | 0L, VCN_PULSO_PADRAO_MS);
  saida.manutencao = c["modo_manutencao"] | false;
  saida.pedidoWifi = c["modo_config_wifi"] | false;
  const char *ssid = c["wifi_setup_ssid"] | "";
  saida.apSsid = vcn::ssidValido(ssid) ? String(ssid) : String(VCN_AP_SSID_PADRAO);
  saida.nome = String(c["nome_dispositivo"] | "");
  return Resultado::Ok;
}

Resultado Supabase::confirmarModoWifi() {
  Resposta r = requisitar("PATCH", CAMINHO_CONFIRMAR_WIFI, "{\"modo_config_wifi\":false}", true,
                          PREFER_RETORNO);
  if (r.status != 200) return porStatus(r.status);
  JsonDocument doc;
  if (deserializeJson(doc, r.corpo)) return Resultado::Falha;
  JsonArray lista = doc.as<JsonArray>();
  if (lista.isNull() || lista.size() != 1) return Resultado::Vazio;
  return (lista[0]["modo_config_wifi"] | true) ? Resultado::Falha : Resultado::Ok;
}
