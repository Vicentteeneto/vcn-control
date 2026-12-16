// Testes das regras puras do firmware (vcn_logica.cpp), compilados no computador.
// Executados por tests/firmware.test.cjs dentro de `npm test`.
#include <cstdio>
#include <cstdlib>
#include <string>

#include "vcn_logica.h"

using namespace vcn;

static int falhas = 0;
static int total = 0;

#define CONFERIR(expr)                                                  \
  do {                                                                  \
    ++total;                                                            \
    if (!(expr)) {                                                      \
      ++falhas;                                                         \
      std::fprintf(stderr, "FALHOU %s:%d: %s\n", __FILE__, __LINE__, #expr); \
    }                                                                   \
  } while (0)

static uint32_t sequencia = 0;
static uint32_t aleatorioFixo() { return sequencia++ * 2654435761u; }
static uint32_t sempreMaximo() {
  static int n = 0;
  return (n++ < 3) ? UINT32_MAX : 7u;  // força o descarte do viés e depois segue
}

int main() {
  // Ações reconhecidas: só as três que o banco pode entregar.
  CONFERIR(classificarAcao("abrir") == Acao::Abrir);
  CONFERIR(classificarAcao("fechar") == Acao::Fechar);
  CONFERIR(classificarAcao("reiniciar_esp32") == Acao::Reiniciar);
  CONFERIR(classificarAcao("config_wifi") == Acao::Desconhecida);
  CONFERIR(classificarAcao("ABRIR") == Acao::Desconhecida);
  CONFERIR(classificarAcao("") == Acao::Desconhecida);
  CONFERIR(classificarAcao(nullptr) == Acao::Desconhecida);

  // UUID entra na URL: formato estrito, nada de injeção na consulta.
  CONFERIR(uuidValido("11111111-1111-4111-8111-111111111111"));
  CONFERIR(uuidValido("ABCDEFab-cdef-4abc-8def-0123456789ab"));
  CONFERIR(!uuidValido("11111111-1111-4111-8111-11111111111"));
  CONFERIR(!uuidValido("11111111-1111-4111-8111-1111111111111"));
  CONFERIR(!uuidValido("11111111-1111-4111-8111-11111111111g"));
  CONFERIR(!uuidValido("11111111x1111-4111-8111-111111111111"));
  CONFERIR(!uuidValido("11111111-1111-4111-8111-111111111111&executado=eq.true"));
  CONFERIR(!uuidValido(nullptr));
  CONFERIR(caminhoConfirmacao("11111111-1111-4111-8111-111111111111") ==
           "/rest/v1/comandos?id=eq.11111111-1111-4111-8111-111111111111"
           "&executado=eq.false&select=id,acao,executado,expirado");
  CONFERIR(caminhoConfirmacao("x&id=neq.0").empty());

  // Pulso: mesmos limites do banco (vcn_config_limites).
  CONFERIR(limitarPulsoMs(400, 400) == 400);
  CONFERIR(limitarPulsoMs(100, 400) == 100);
  CONFERIR(limitarPulsoMs(2000, 400) == 2000);
  CONFERIR(limitarPulsoMs(99, 400) == 400);
  CONFERIR(limitarPulsoMs(2001, 400) == 400);
  CONFERIR(limitarPulsoMs(-5, 400) == 400);
  CONFERIR(limitarPulsoMs(0, 400) == 400);

  // Recuo exponencial com teto.
  CONFERIR(atrasoRecuoMs(0, 1000, 8000) == 1000);
  CONFERIR(atrasoRecuoMs(1, 1000, 8000) == 2000);
  CONFERIR(atrasoRecuoMs(2, 1000, 8000) == 4000);
  CONFERIR(atrasoRecuoMs(3, 1000, 8000) == 8000);
  CONFERIR(atrasoRecuoMs(200, 1000, 8000) == 8000);
  CONFERIR(atrasoRecuoMs(5, 5000, 60000) == 60000);
  CONFERIR(atrasoRecuoMs(255, 3000000000u, 4000000000u) == 4000000000u);

  // Renovação da sessão: 5 min antes, entre 30 s e 55 min.
  CONFERIR(renovarSessaoEmMs(3600) == 3300000u);
  CONFERIR(renovarSessaoEmMs(600) == 300000u);
  CONFERIR(renovarSessaoEmMs(60) == 30000u);
  CONFERIR(renovarSessaoEmMs(-1) == 30000u);
  CONFERIR(renovarSessaoEmMs(86400) == 3300000u);

  // Prazos atravessando a virada do millis().
  CONFERIR(prazoAtingido(1500, 500, 1000));
  CONFERIR(!prazoAtingido(1499, 500, 1000));
  CONFERIR(prazoAtingido(200, 0xFFFFFF00u, 300));
  CONFERIR(!prazoAtingido(10, 0xFFFFFF00u, 300));
  CONFERIR(momentoChegou(1000, 1000));
  CONFERIR(!momentoChegou(999, 1000));
  CONFERIR(momentoChegou(50, 0xFFFFFFF0u));
  CONFERIR(!momentoChegou(0xFFFFFFF0u, 50));

  // HTML do portal: nome de rede vindo do ar não vira código.
  CONFERIR(escaparHtml("<script>alert('x')</script>") ==
           "&lt;script&gt;alert(&#39;x&#39;)&lt;/script&gt;");
  CONFERIR(escaparHtml("a\"b&c") == "a&quot;b&amp;c");
  CONFERIR(escaparHtml("Casa 2.4G") == "Casa 2.4G");

  CONFERIR(normalizarUrl("  https://abc.supabase.co/// ") == "https://abc.supabase.co");
  CONFERIR(normalizarUrl("   ").empty());

  // Validações do portal.
  CONFERIR(ssidValido("Casa"));
  CONFERIR(ssidValido(std::string(32, 'a')));
  CONFERIR(!ssidValido(""));
  CONFERIR(!ssidValido(std::string(33, 'a')));
  CONFERIR(!ssidValido(std::string("a\nb")));

  CONFERIR(senhaWifiValida(""));
  CONFERIR(senhaWifiValida("12345678"));
  CONFERIR(!senhaWifiValida("1234567"));
  CONFERIR(senhaWifiValida(std::string(63, 'x')));
  CONFERIR(senhaWifiValida(std::string(64, 'a')));   // PSK em hexadecimal
  CONFERIR(!senhaWifiValida(std::string(64, 'z')));
  CONFERIR(!senhaWifiValida(std::string("senha\tcom\ttab")));

  CONFERIR(urlSupabaseValida("https://hbdfxvscxnjbfntlhkko.supabase.co"));
  CONFERIR(urlSupabaseValida("https://localhost.test:8443"));
  CONFERIR(!urlSupabaseValida("http://abc.supabase.co"));
  CONFERIR(!urlSupabaseValida("https://abc.supabase.co/rest"));
  CONFERIR(!urlSupabaseValida("https://user@abc.supabase.co"));
  CONFERIR(!urlSupabaseValida("https://semponto"));
  CONFERIR(!urlSupabaseValida("https://"));
  CONFERIR(!urlSupabaseValida("https://abc.supabase.co\"><script>"));

  // Chaves: a publicável passa; secretas e service_role nunca.
  CONFERIR(chavePublicaValida("sb_publishable_UNSze5dx3h5Vxf9Y8U3FYA_YJnkbl7T"));
  CONFERIR(!chaveSecreta("sb_publishable_UNSze5dx3h5Vxf9Y8U3FYA_YJnkbl7T"));
  CONFERIR(chaveSecreta("sb_secret_0123456789abcdefghijklmnop"));
  CONFERIR(!chavePublicaValida("sb_secret_0123456789abcdefghijklmnop"));
  // JWTs fictícios: payload {"role":"anon"} e {"role":"service_role"} em base64url.
  const std::string jwtAnon = "eyJhbGciOiJIUzI1NiJ9.eyJyb2xlIjoiYW5vbiJ9.c2lnbmF0dXJh";
  const std::string jwtServico = "eyJhbGciOiJIUzI1NiJ9.eyJyb2xlIjoic2VydmljZV9yb2xlIn0.c2lnbmF0dXJh";
  CONFERIR(!chaveSecreta(jwtAnon));
  CONFERIR(chavePublicaValida(jwtAnon));
  CONFERIR(chaveSecreta(jwtServico));
  CONFERIR(!chavePublicaValida(jwtServico));
  CONFERIR(!chavePublicaValida("curta"));
  CONFERIR(!chavePublicaValida("sb_publishable_com espaço_aaaaaaaaaaaa"));

  CONFERIR(emailValido("esp32@vcn.local"));
  CONFERIR(!emailValido("esp32vcn.local"));
  CONFERIR(!emailValido("@vcn.local"));
  CONFERIR(!emailValido("esp32@"));
  CONFERIR(!emailValido("a@b@c"));
  CONFERIR(!emailValido("a b@c.d"));
  CONFERIR(!emailValido("\"a\"@c.d"));

  CONFERIR(senhaDispositivoValida("123456"));
  CONFERIR(!senhaDispositivoValida("12345"));
  CONFERIR(!senhaDispositivoValida(std::string(129, 'a')));
  CONFERIR(senhaApValida("abcd1234"));
  CONFERIR(!senhaApValida("abc 1234"));
  CONFERIR(!senhaApValida("abc1234"));
  CONFERIR(!senhaApValida(std::string(64, 'a')));

  // Senha inicial da rede de configuração.
  const std::string s1 = gerarSenhaAp(aleatorioFixo);
  CONFERIR(s1.size() == 12);
  CONFERIR(senhaApValida(s1));
  CONFERIR(s1.find_first_of("0O1lI") == std::string::npos);
  const std::string s2 = gerarSenhaAp(aleatorioFixo);
  CONFERIR(s1 != s2);
  const std::string s3 = gerarSenhaAp(sempreMaximo);
  CONFERIR(s3.size() == 12);

  // LED: cada estado tem um padrão distinto.
  CONFERIR(ledAceso(EstadoLed::Online, 100) && !ledAceso(EstadoLed::Online, 2010));
  CONFERIR(ledAceso(EstadoLed::SemWifi, 100) && !ledAceso(EstadoLed::SemWifi, 600));
  CONFERIR(ledAceso(EstadoLed::SemServidor, 100) && !ledAceso(EstadoLed::SemServidor, 200) &&
           ledAceso(EstadoLed::SemServidor, 350) && !ledAceso(EstadoLed::SemServidor, 1000));
  CONFERIR(ledAceso(EstadoLed::Portal, 50) && !ledAceso(EstadoLed::Portal, 150));

  std::printf("%d de %d verificações do firmware passaram.\n", total - falhas, total);
  return falhas == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
