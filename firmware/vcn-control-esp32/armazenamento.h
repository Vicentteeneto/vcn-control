// Configuração local gravada na NVS (namespace "vcn"). É aqui, e não no
// código, que ficam a senha do Wi-Fi e a senha da conta do dispositivo.
#pragma once

#include <Arduino.h>

struct ConfigLocal {
  String wifiSsid;
  String wifiSenha;
  String supabaseUrl;
  String chavePublica;
  String email;
  String senhaDispositivo;
  String apSsid;   // nome da rede de configuração (vem do banco: wifi_setup_ssid)
  String apSenha;  // senha WPA2 da rede de configuração

  // Wi-Fi, servidor e conta do dispositivo preenchidos.
  bool completa() const;
};

// Lê a NVS. Na primeira vez, aproveita o Wi-Fi gravado pelo firmware anterior
// (namespace "wifi", chaves "ssid"/"pass") e usa os padrões públicos de config.h.
void carregarConfig(ConfigLocal &cfg);

// Grava tudo o que o portal confirmou.
bool salvarConfig(const ConfigLocal &cfg);

// Atualiza só o nome da rede de configuração quando o banco muda wifi_setup_ssid.
void salvarApSsid(const String &ssid);

// Garante uma senha para a rede de configuração (gera e grava na primeira vez).
String garantirSenhaAp(ConfigLocal &cfg);
