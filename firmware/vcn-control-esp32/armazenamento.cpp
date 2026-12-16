#include "armazenamento.h"

#include <Preferences.h>
#include <esp_random.h>

#include "config.h"
#include "vcn_logica.h"

namespace {

const char *const NS = "vcn";

uint32_t aleatorioHardware() { return esp_random(); }

String lerTexto(Preferences &p, const char *chave, const char *padrao) {
  return p.isKey(chave) ? p.getString(chave, padrao) : String(padrao);
}

}  // namespace

bool ConfigLocal::completa() const {
  return wifiSsid.length() > 0 && supabaseUrl.length() > 0 && chavePublica.length() > 0 &&
         email.length() > 0 && senhaDispositivo.length() > 0;
}

void carregarConfig(ConfigLocal &cfg) {
  Preferences p;
  p.begin(NS, true);
  cfg.wifiSsid = lerTexto(p, "wifi_ssid", "");
  cfg.wifiSenha = lerTexto(p, "wifi_senha", "");
  cfg.supabaseUrl = lerTexto(p, "sb_url", VCN_SUPABASE_URL_PADRAO);
  cfg.chavePublica = lerTexto(p, "sb_chave", VCN_SUPABASE_CHAVE_PUBLICA_PADRAO);
  cfg.email = lerTexto(p, "email", VCN_EMAIL_DISPOSITIVO_PADRAO);
  cfg.senhaDispositivo = lerTexto(p, "senha", "");
  cfg.apSsid = lerTexto(p, "ap_ssid", VCN_AP_SSID_PADRAO);
  cfg.apSenha = lerTexto(p, "ap_senha", "");
  p.end();

  if (cfg.wifiSsid.length() == 0) {
    // Migração: o firmware anterior guardava o Wi-Fi em "wifi"/"ssid" e "pass".
    Preferences antigo;
    if (antigo.begin("wifi", true)) {
      cfg.wifiSsid = lerTexto(antigo, "ssid", "");
      cfg.wifiSenha = lerTexto(antigo, "pass", "");
      antigo.end();
    }
  }
}

bool salvarConfig(const ConfigLocal &cfg) {
  Preferences p;
  if (!p.begin(NS, false)) return false;
  bool ok = true;
  ok &= p.putString("wifi_ssid", cfg.wifiSsid) == cfg.wifiSsid.length();
  ok &= p.putString("wifi_senha", cfg.wifiSenha) == cfg.wifiSenha.length();
  ok &= p.putString("sb_url", cfg.supabaseUrl) > 0;
  ok &= p.putString("sb_chave", cfg.chavePublica) > 0;
  ok &= p.putString("email", cfg.email) > 0;
  ok &= p.putString("senha", cfg.senhaDispositivo) > 0;
  ok &= p.putString("ap_senha", cfg.apSenha) > 0;
  p.end();
  return ok;
}

void salvarApSsid(const String &ssid) {
  Preferences p;
  if (!p.begin(NS, false)) return;
  if (p.getString("ap_ssid", VCN_AP_SSID_PADRAO) != ssid) p.putString("ap_ssid", ssid);
  p.end();
}

String garantirSenhaAp(ConfigLocal &cfg) {
  if (vcn::senhaApValida(cfg.apSenha.c_str())) return cfg.apSenha;
  cfg.apSenha = vcn::gerarSenhaAp(aleatorioHardware).c_str();
  Preferences p;
  if (p.begin(NS, false)) {
    p.putString("ap_senha", cfg.apSenha);
    p.end();
  }
  return cfg.apSenha;
}
