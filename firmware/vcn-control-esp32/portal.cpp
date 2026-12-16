#include "portal.h"

#include <DNSServer.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_task_wdt.h>

#include "config.h"
#include "hardware.h"
#include "vcn_logica.h"

namespace {

const int MAX_REDES = 20;

String esc(const String &s) { return String(vcn::escaparHtml(s.c_str()).c_str()); }

String aparado(const String &s) {
  String t = s;
  t.trim();
  return t;
}

const char *textoMotivo(MotivoPortal m) {
  switch (m) {
    case MotivoPortal::PrimeiraConfiguracao: return "Primeira configuração: faltam o Wi-Fi ou a senha da conta do dispositivo.";
    case MotivoPortal::PedidoDoApp: return "Aberto a pedido do painel do VCN Control.";
    case MotivoPortal::Botao: return "Aberto pelo botão da placa.";
    case MotivoPortal::SemWifi: return "A placa não conseguiu entrar no Wi-Fi salvo.";
  }
  return "";
}

const char CSS[] =
    ":root{--bg:#040E1C;--card:#081A30;--borda:#1B365E;--texto:#F5F7FA;--texto3:#8A9BB5;"
    "--marca:#0866FF;--marca2:#7FD3FF;--foco:#18E1DF;--erro:#F05252;--ok:#22C55E;"
    "--r:14px;--tap:44px;--fs-sm:.875rem;--fs-md:1rem;--fs-lg:1.25rem}"
    "*{box-sizing:border-box}"
    "body{margin:0;background:var(--bg);color:var(--texto);"
    "font:var(--fs-md)/1.5 -apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,sans-serif}"
    "main{max-width:32rem;margin:0 auto;padding:1.5rem 1rem 3rem}"
    "h1{font-size:var(--fs-lg);margin:0 0 .25rem}"
    ".faixa{height:4px;border-radius:2px;margin:0 0 1.25rem;"
    "background:linear-gradient(90deg,#18E1DF,#10A8FF 35%,#0866FF 70%,#173ED5)}"
    ".sub,.ajuda,.info{color:var(--texto3);font-size:var(--fs-sm)}"
    ".sub{margin:0 0 1.25rem}.ajuda{margin:.25rem 0 0}"
    "fieldset{border:1px solid var(--borda);border-radius:var(--r);padding:1rem;margin:0 0 1rem;background:var(--card)}"
    "legend{padding:0 .5rem;font-weight:700}"
    "label{display:block;font-weight:600;margin:.75rem 0 .25rem}"
    "input:not([type=checkbox]){width:100%;min-height:var(--tap);padding:.625rem .75rem;border-radius:10px;"
    "border:1px solid var(--borda);background:var(--bg);color:var(--texto);font:inherit}"
    ".check{display:flex;align-items:center;gap:.5rem;min-height:var(--tap);font-weight:400;margin:.25rem 0 0}"
    ".check input{width:1.25rem;height:1.25rem;margin:0}"
    "button{width:100%;min-height:var(--tap);border:0;border-radius:var(--r);background:var(--marca);"
    "color:#fff;font:inherit;font-weight:700;padding:.75rem;cursor:pointer}"
    "a{color:var(--marca2);display:inline-flex;align-items:center;min-height:var(--tap)}"
    "summary{cursor:pointer;min-height:var(--tap);display:flex;align-items:center;font-weight:700}"
    ":focus-visible{outline:3px solid var(--foco);outline-offset:2px}"
    ".erros{border:1px solid var(--erro);background:rgba(240,82,82,.1);border-radius:var(--r);padding:.75rem 1rem;margin:0 0 1rem}"
    ".erros ul{margin:.25rem 0 0;padding-left:1.25rem}"
    ".ok{border:1px solid var(--ok);background:rgba(34,197,94,.1);border-radius:var(--r);padding:1rem}";

class Portal {
 public:
  Portal(ConfigLocal &cfg, MotivoPortal motivo) : cfg_(cfg), motivo_(motivo), servidor_(80) {}

  void executar() {
    const String senhaAp = garantirSenhaAp(cfg_);
    WiFi.disconnect(true);
    delay(100);
    WiFi.mode(WIFI_AP_STA);  // STA ligado só para listar as redes próximas
    WiFi.softAP(cfg_.apSsid.c_str(), senhaAp.c_str());
    delay(200);
    const IPAddress ip = WiFi.softAPIP();
    ipTexto_ = ip.toString();

    Serial.println(F("[VCN] Portal de configuração aberto."));
    Serial.printf("[VCN]   Motivo: %s\n", textoMotivo(motivo_));
    Serial.printf("[VCN]   Rede: %s\n", cfg_.apSsid.c_str());
    Serial.printf("[VCN]   Senha da rede: %s\n", senhaAp.c_str());
    Serial.printf("[VCN]   Endereço: http://%s/\n", ipTexto_.c_str());

    escanear();
    dns_.start(53, "*", ip);
    servidor_.on("/", HTTP_GET, [this]() { paginaFormulario(String()); });
    servidor_.on("/redes", HTTP_GET, [this]() {
      escanear();
      redirecionar("/");
    });
    servidor_.on("/salvar", HTTP_POST, [this]() { salvar(); });
    servidor_.onNotFound([this]() { redirecionar("/"); });  // detecção de portal cativo
    servidor_.begin();

    ultimaAtividade_ = millis();
    const bool comPrazo = motivo_ != MotivoPortal::PrimeiraConfiguracao;
    for (;;) {
      esp_task_wdt_reset();
      dns_.processNextRequest();
      servidor_.handleClient();
      atualizarLed(vcn::EstadoLed::Portal);
      const uint32_t agora = millis();
      if (reiniciar_ && vcn::prazoAtingido(agora, reiniciarDesde_, 1500)) break;
      if (comPrazo && !reiniciar_ && vcn::prazoAtingido(agora, ultimaAtividade_, VCN_PORTAL_TIMEOUT_MS)) {
        Serial.println(F("[VCN] Portal sem uso pelo prazo; voltando à operação normal."));
        break;
      }
      delay(2);
    }
    servidor_.stop();
    dns_.stop();
    WiFi.softAPdisconnect(true);
    delay(200);
    ESP.restart();
  }

 private:
  void escanear() {
    esp_task_wdt_reset();
    redes_ = "";
    const int n = WiFi.scanNetworks();
    esp_task_wdt_reset();
    String vistas = "\n";
    int incluidas = 0;
    for (int i = 0; i < n && incluidas < MAX_REDES; ++i) {
      const String ssid = WiFi.SSID(i);
      if (ssid.length() == 0 || vistas.indexOf("\n" + ssid + "\n") >= 0) continue;
      vistas += ssid + "\n";
      redes_ += "<option value=\"" + esc(ssid) + "\"></option>";
      ++incluidas;
    }
    WiFi.scanDelete();
  }

  void redirecionar(const char *caminho) {
    ultimaAtividade_ = millis();
    servidor_.sendHeader("Location", String("http://") + ipTexto_ + caminho, true);
    servidor_.send(302, "text/plain", "");
  }

  void enviar(const String &corpo) {
    ultimaAtividade_ = millis();
    servidor_.sendHeader("Cache-Control", "no-store");
    servidor_.send(200, "text/html; charset=utf-8", corpo);
  }

  String inicioPagina(const char *titulo) {
    String h;
    h.reserve(7000);
    h += F("<!doctype html><html lang=\"pt-BR\"><head><meta charset=\"utf-8\">"
           "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
           "<meta name=\"color-scheme\" content=\"dark\"><title>");
    h += titulo;
    h += F("</title><style>");
    h += CSS;
    h += F("</style></head><body><main><div class=\"faixa\" aria-hidden=\"true\"></div>");
    return h;
  }

  void paginaFormulario(const String &erros) {
    String h = inicioPagina("Configurar VCN Control");
    h += F("<h1>Configurar VCN Control</h1><p class=\"sub\">");
    h += textoMotivo(motivo_);
    h += F("</p>");
    if (erros.length() > 0) {
      h += F("<div class=\"erros\" role=\"alert\" id=\"erros\"><strong>Revise os campos:</strong><ul>");
      h += erros;
      h += F("</ul></div>");
    }
    const bool temSenhaWifi = cfg_.wifiSenha.length() > 0;
    const bool temSenhaDispositivo = cfg_.senhaDispositivo.length() > 0;

    h += F("<form method=\"post\" action=\"/salvar\" novalidate>"
           "<fieldset><legend>Wi-Fi da casa</legend>"
           "<label for=\"ssid\">Nome da rede</label>"
           "<input id=\"ssid\" name=\"ssid\" list=\"redes\" maxlength=\"32\" required autocomplete=\"off\" "
           "autocapitalize=\"none\" spellcheck=\"false\" value=\"");
    h += esc(cfg_.wifiSsid);
    h += F("\"><datalist id=\"redes\">");
    h += redes_;
    h += F("</datalist><p class=\"ajuda\"><a href=\"/redes\">Procurar redes de novo</a></p>"
           "<label for=\"wifi_senha\">Senha do Wi-Fi</label>"
           "<input id=\"wifi_senha\" name=\"wifi_senha\" type=\"password\" maxlength=\"64\" "
           "autocomplete=\"off\" aria-describedby=\"ajuda_wifi\">"
           "<p class=\"ajuda\" id=\"ajuda_wifi\">");
    h += temSenhaWifi ? F("Em branco mantém a senha salva, se a rede for a mesma.")
                      : F("Mínimo de 8 caracteres.");
    h += F("</p><label class=\"check\"><input type=\"checkbox\" name=\"wifi_aberta\" value=\"1\">"
           "Rede aberta, sem senha</label></fieldset>"
           "<fieldset><legend>Conta do dispositivo</legend>"
           "<label for=\"senha\">Senha da conta ");
    h += esc(cfg_.email);
    h += F("</label><input id=\"senha\" name=\"senha\" type=\"password\" maxlength=\"128\" "
           "autocomplete=\"current-password\" aria-describedby=\"ajuda_senha\">"
           "<p class=\"ajuda\" id=\"ajuda_senha\">");
    h += temSenhaDispositivo ? F("Em branco mantém a senha salva.")
                             : F("É a senha da conta do ESP32 no Supabase.");
    h += F("</p></fieldset>"
           "<details><summary>Avançado</summary><fieldset>"
           "<label for=\"email\">E-mail da conta do dispositivo</label>"
           "<input id=\"email\" name=\"email\" type=\"email\" inputmode=\"email\" maxlength=\"254\" "
           "autocomplete=\"username\" autocapitalize=\"none\" spellcheck=\"false\" value=\"");
    h += esc(cfg_.email);
    h += F("\"><label for=\"sb_url\">Endereço do Supabase</label>"
           "<input id=\"sb_url\" name=\"sb_url\" type=\"url\" inputmode=\"url\" maxlength=\"200\" "
           "autocapitalize=\"none\" spellcheck=\"false\" value=\"");
    h += esc(cfg_.supabaseUrl);
    h += F("\"><label for=\"sb_chave\">Chave publicável</label>"
           "<input id=\"sb_chave\" name=\"sb_chave\" maxlength=\"512\" autocapitalize=\"none\" "
           "spellcheck=\"false\" aria-describedby=\"ajuda_chave\" value=\"");
    h += esc(cfg_.chavePublica);
    h += F("\"><p class=\"ajuda\" id=\"ajuda_chave\">Use a chave publicável (anon). "
           "Chaves secretas ou service_role são recusadas.</p>"
           "<label for=\"ap_senha\">Nova senha desta rede de configuração</label>"
           "<input id=\"ap_senha\" name=\"ap_senha\" type=\"password\" maxlength=\"63\" "
           "autocomplete=\"new-password\" aria-describedby=\"ajuda_ap\">"
           "<p class=\"ajuda\" id=\"ajuda_ap\">Em branco mantém a atual. Mínimo de 8 caracteres, sem espaços.</p>"
           "</fieldset></details>"
           "<button type=\"submit\">Salvar e reiniciar</button></form>"
           "<p class=\"info\">Firmware ");
    h += VCN_FIRMWARE_VERSAO;
    h += F(" · ");
    h += WiFi.macAddress();
    h += F("</p></main></body></html>");
    enviar(h);
  }

  void salvar() {
    ConfigLocal nova = cfg_;
    String erros;
    auto erro = [&erros](const char *texto) {
      erros += "<li>";
      erros += texto;
      erros += "</li>";
    };

    nova.wifiSsid = servidor_.arg("ssid");
    const bool aberta = servidor_.hasArg("wifi_aberta");
    const String senhaWifi = servidor_.arg("wifi_senha");
    if (!vcn::ssidValido(nova.wifiSsid.c_str())) erro("Informe o nome da rede Wi-Fi (até 32 caracteres).");
    if (aberta) {
      nova.wifiSenha = "";
    } else if (senhaWifi.length() > 0) {
      nova.wifiSenha = senhaWifi;
      if (!vcn::senhaWifiValida(senhaWifi.c_str())) erro("A senha do Wi-Fi precisa ter de 8 a 63 caracteres.");
    } else if (nova.wifiSsid != cfg_.wifiSsid || cfg_.wifiSenha.length() == 0) {
      erro("Informe a senha do Wi-Fi ou marque \"Rede aberta\".");
    }

    const String senha = servidor_.arg("senha");
    if (senha.length() > 0) nova.senhaDispositivo = senha;
    if (!vcn::senhaDispositivoValida(nova.senhaDispositivo.c_str())) erro("Informe a senha da conta do dispositivo.");

    nova.email = aparado(servidor_.arg("email"));
    if (!vcn::emailValido(nova.email.c_str())) erro("E-mail da conta do dispositivo inválido.");

    nova.supabaseUrl = String(vcn::normalizarUrl(servidor_.arg("sb_url").c_str()).c_str());
    if (!vcn::urlSupabaseValida(nova.supabaseUrl.c_str())) erro("Endereço do Supabase deve ser https://projeto.supabase.co.");

    nova.chavePublica = aparado(servidor_.arg("sb_chave"));
    if (vcn::chaveSecreta(nova.chavePublica.c_str())) {
      erro("Essa é uma chave secreta. Ela daria acesso total ao banco e não pode ficar na placa.");
    } else if (!vcn::chavePublicaValida(nova.chavePublica.c_str())) {
      erro("Chave publicável inválida.");
    }

    const String senhaAp = servidor_.arg("ap_senha");
    if (senhaAp.length() > 0) {
      nova.apSenha = senhaAp;
      if (!vcn::senhaApValida(senhaAp.c_str())) erro("A senha da rede de configuração precisa ter de 8 a 63 caracteres, sem espaços.");
    }

    if (erros.length() > 0) {
      paginaFormulario(erros);
      return;
    }
    if (!salvarConfig(nova)) {
      paginaFormulario("<li>Não foi possível gravar na memória da placa. Tente de novo.</li>");
      return;
    }
    cfg_ = nova;
    Serial.printf("[VCN] Configuração salva. Wi-Fi: %s\n", nova.wifiSsid.c_str());

    String h = inicioPagina("Configuração salva");
    h += F("<div class=\"ok\" role=\"status\"><h1>Configuração salva</h1><p>A placa vai reiniciar e entrar na rede <strong>");
    h += esc(nova.wifiSsid);
    h += F("</strong>. Em cerca de 30 segundos o painel deve mostrar <strong>Arduino: Online</strong>.</p>"
           "<p class=\"info\">Se continuar Offline, segure o botão BOOT da placa por 5 segundos para abrir esta página de novo.</p>"
           "</div></main></body></html>");
    enviar(h);
    reiniciar_ = true;
    reiniciarDesde_ = millis();
  }

  ConfigLocal &cfg_;
  MotivoPortal motivo_;
  WebServer servidor_;
  DNSServer dns_;
  String ipTexto_;
  String redes_;
  uint32_t ultimaAtividade_ = 0;
  bool reiniciar_ = false;
  uint32_t reiniciarDesde_ = 0;
};

}  // namespace

void executarPortal(ConfigLocal &cfg, MotivoPortal motivo) {
  Portal portal(cfg, motivo);
  portal.executar();
}
