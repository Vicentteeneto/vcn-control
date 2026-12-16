#include "vcn_logica.h"

#include <cstring>

namespace vcn {

namespace {

bool hex(char c) {
  return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

bool temControleOuAspas(const std::string &s) {
  for (unsigned char c : s) {
    if (c < 0x20 || c == 0x7F || c == '"' || c == '\'' || c == '<' || c == '>' || c == '\\') return true;
  }
  return false;
}

int valorBase64(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+' || c == '-') return 62;
  if (c == '/' || c == '_') return 63;
  return -1;
}

// Decodifica base64/base64url sem preenchimento; texto inválido devolve vazio.
std::string decodificarBase64(const std::string &entrada) {
  std::string saida;
  uint32_t acumulado = 0;
  int bits = 0;
  for (char c : entrada) {
    if (c == '=') break;
    int v = valorBase64(c);
    if (v < 0) return std::string();
    acumulado = (acumulado << 6) | static_cast<uint32_t>(v);
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      saida.push_back(static_cast<char>((acumulado >> bits) & 0xFF));
    }
  }
  return saida;
}

}  // namespace

Acao classificarAcao(const char *acao) {
  if (acao == nullptr) return Acao::Desconhecida;
  if (std::strcmp(acao, "abrir") == 0) return Acao::Abrir;
  if (std::strcmp(acao, "fechar") == 0) return Acao::Fechar;
  if (std::strcmp(acao, "reiniciar_esp32") == 0) return Acao::Reiniciar;
  return Acao::Desconhecida;
}

bool uuidValido(const char *id) {
  if (id == nullptr || std::strlen(id) != 36) return false;
  for (int i = 0; i < 36; ++i) {
    const bool hifen = (i == 8 || i == 13 || i == 18 || i == 23);
    if (hifen ? id[i] != '-' : !hex(id[i])) return false;
  }
  return true;
}

std::string caminhoConfirmacao(const char *id) {
  if (!uuidValido(id)) return std::string();
  // executado=eq.false: só reivindica se ninguém confirmou antes (no máximo uma vez).
  return std::string("/rest/v1/comandos?id=eq.") + id +
         "&executado=eq.false&select=id,acao,executado,expirado";
}

uint32_t limitarPulsoMs(long valor, uint32_t padrao) {
  if (valor < 100 || valor > 2000) return padrao;
  return static_cast<uint32_t>(valor);
}

uint32_t atrasoRecuoMs(uint8_t falhas, uint32_t base, uint32_t maximo) {
  uint32_t atraso = base;
  for (uint8_t i = 0; i < falhas && atraso < maximo; ++i) {
    atraso = (atraso > maximo / 2) ? maximo : atraso * 2;
  }
  return atraso > maximo ? maximo : atraso;
}

uint32_t renovarSessaoEmMs(long expiresInS) {
  long segundos = expiresInS - 300;
  if (segundos < 30) segundos = 30;
  if (segundos > 3300) segundos = 3300;
  return static_cast<uint32_t>(segundos) * 1000UL;
}

bool prazoAtingido(uint32_t agora, uint32_t inicio, uint32_t duracao) {
  return static_cast<uint32_t>(agora - inicio) >= duracao;
}

bool momentoChegou(uint32_t agora, uint32_t alvo) {
  return static_cast<int32_t>(agora - alvo) >= 0;
}

std::string escaparHtml(const std::string &texto) {
  std::string saida;
  saida.reserve(texto.size());
  for (char c : texto) {
    switch (c) {
      case '&': saida += "&amp;"; break;
      case '<': saida += "&lt;"; break;
      case '>': saida += "&gt;"; break;
      case '"': saida += "&quot;"; break;
      case '\'': saida += "&#39;"; break;
      default: saida.push_back(c);
    }
  }
  return saida;
}

std::string normalizarUrl(const std::string &url) {
  size_t inicio = url.find_first_not_of(" \t\r\n");
  if (inicio == std::string::npos) return std::string();
  size_t fim = url.find_last_not_of(" \t\r\n");
  std::string s = url.substr(inicio, fim - inicio + 1);
  while (!s.empty() && s.back() == '/') s.pop_back();
  return s;
}

bool ssidValido(const std::string &ssid) {
  if (ssid.empty() || ssid.size() > 32) return false;
  for (unsigned char c : ssid) {
    if (c < 0x20 || c == 0x7F) return false;
  }
  return true;
}

bool senhaWifiValida(const std::string &senha) {
  if (senha.empty()) return true;
  if (senha.size() == 64) {
    for (char c : senha) {
      if (!hex(c)) return false;
    }
    return true;
  }
  if (senha.size() < 8 || senha.size() > 63) return false;
  for (unsigned char c : senha) {
    if (c < 0x20 || c > 0x7E) return false;
  }
  return true;
}

bool urlSupabaseValida(const std::string &url) {
  const std::string prefixo = "https://";
  if (url.size() <= prefixo.size() || url.size() > 200) return false;
  if (url.compare(0, prefixo.size(), prefixo) != 0) return false;
  const std::string host = url.substr(prefixo.size());
  if (host.find('.') == std::string::npos || host.front() == '.' || host.back() == '.') return false;
  for (char c : host) {
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                    c == '.' || c == '-' || c == ':';
    if (!ok) return false;  // só o host: sem caminho, consulta, usuário ou espaços
  }
  return true;
}

bool chaveSecreta(const std::string &chave) {
  if (chave.rfind("sb_secret_", 0) == 0) return true;
  // Chaves antigas em JWT: o papel fica no segundo trecho (payload).
  const size_t p1 = chave.find('.');
  if (p1 == std::string::npos) return false;
  const size_t p2 = chave.find('.', p1 + 1);
  if (p2 == std::string::npos) return false;
  const std::string payload = decodificarBase64(chave.substr(p1 + 1, p2 - p1 - 1));
  return payload.find("service_role") != std::string::npos;
}

bool chavePublicaValida(const std::string &chave) {
  if (chave.size() < 20 || chave.size() > 512) return false;
  for (char c : chave) {
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                    c == '_' || c == '-' || c == '.';
    if (!ok) return false;
  }
  return !chaveSecreta(chave);
}

bool emailValido(const std::string &email) {
  if (email.size() < 3 || email.size() > 254 || temControleOuAspas(email)) return false;
  const size_t arroba = email.find('@');
  if (arroba == std::string::npos || arroba == 0 || arroba == email.size() - 1) return false;
  if (email.find('@', arroba + 1) != std::string::npos) return false;
  return email.find(' ') == std::string::npos;
}

bool senhaDispositivoValida(const std::string &senha) {
  if (senha.size() < 6 || senha.size() > 128) return false;
  for (unsigned char c : senha) {
    if (c < 0x20 || c == 0x7F) return false;
  }
  return true;
}

bool senhaApValida(const std::string &senha) {
  if (senha.size() < 8 || senha.size() > 63) return false;
  for (unsigned char c : senha) {
    if (c < 0x21 || c > 0x7E) return false;  // ASCII visível, sem espaço
  }
  return true;
}

std::string gerarSenhaAp(uint32_t (*aleatorio)()) {
  static const char alfabeto[] = "abcdefghijkmnpqrstuvwxyzABCDEFGHJKLMNPQRSTUVWXYZ23456789";
  const uint32_t n = sizeof(alfabeto) - 1;
  // Descarta valores do topo para não favorecer letras (viés do módulo).
  const uint32_t limite = UINT32_MAX - (UINT32_MAX % n);
  std::string senha;
  while (senha.size() < 12) {
    const uint32_t r = aleatorio();
    if (r >= limite) continue;
    senha.push_back(alfabeto[r % n]);
  }
  return senha;
}

bool ledAceso(EstadoLed estado, uint32_t agoraMs) {
  switch (estado) {
    case EstadoLed::Portal:      // pisca rápido
      return (agoraMs % 200) < 100;
    case EstadoLed::SemWifi:     // pisca a cada 0,5 s, como o firmware anterior
      return (agoraMs % 1000) < 500;
    case EstadoLed::SemServidor: {  // duas piscadas a cada 2 s
      const uint32_t t = agoraMs % 2000;
      return t < 150 || (t >= 300 && t < 450);
    }
    case EstadoLed::Online:      // aceso, com um apagão curto a cada 2 s (batimento)
      return (agoraMs % 2000) >= 80;
  }
  return false;
}

}  // namespace vcn
