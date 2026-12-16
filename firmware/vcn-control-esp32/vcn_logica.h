// Regras puras do firmware: sem Arduino, sem rede, testáveis no computador
// (firmware/testes/teste_logica.cpp, executado por `npm test`).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace vcn {

enum class Acao { Abrir, Fechar, Reiniciar, Desconhecida };

// Ações que o firmware sabe executar, na grafia da tabela public.comandos.
Acao classificarAcao(const char *acao);

// UUID canônico (8-4-4-4-12, hexadecimal). Só UUIDs válidos entram na URL.
bool uuidValido(const char *id);

// Caminho do PATCH que reivindica um comando ainda não executado.
// Vazio quando o id é inválido.
std::string caminhoConfirmacao(const char *id);

// Duração do pulso: mesmos limites do banco (100–2000 ms). Fora disso usa o padrão.
uint32_t limitarPulsoMs(long valor, uint32_t padrao);

// Recuo exponencial: base * 2^falhas, limitado a maximo. falhas=0 devolve base.
uint32_t atrasoRecuoMs(uint8_t falhas, uint32_t base, uint32_t maximo);

// Em quanto tempo renovar a sessão, a partir do expires_in (s) do Auth.
// Renova 5 min antes do vencimento; nunca antes de 30 s nem depois de 55 min.
uint32_t renovarSessaoEmMs(long expiresInS);

// Comparação de prazos imune à virada do millis() (~49 dias).
bool prazoAtingido(uint32_t agora, uint32_t inicio, uint32_t duracao);
// Momento agendado já chegou (agendamentos de até ~24 dias à frente).
bool momentoChegou(uint32_t agora, uint32_t alvo);

// Texto seguro para inserir em HTML (atributos e conteúdo).
std::string escaparHtml(const std::string &texto);

// URL do Supabase sem espaços nem barras finais.
std::string normalizarUrl(const std::string &url);

// Validações do portal de configuração.
bool ssidValido(const std::string &ssid);
bool senhaWifiValida(const std::string &senha);          // vazia = rede aberta
bool urlSupabaseValida(const std::string &url);
bool chavePublicaValida(const std::string &chave);       // recusa chaves secretas
bool emailValido(const std::string &email);
bool senhaDispositivoValida(const std::string &senha);
bool senhaApValida(const std::string &senha);

// Chave que daria acesso total ao banco (service_role / sb_secret_).
// Nunca deve ser gravada na placa.
bool chaveSecreta(const std::string &chave);

// Senha inicial da rede de configuração: 12 caracteres sem ambiguidade
// (sem 0/O, 1/l/I). `aleatorio` deve vir do gerador de hardware.
std::string gerarSenhaAp(uint32_t (*aleatorio)());

// LED de estado: padrão de piscadas por situação (ver config.h).
enum class EstadoLed { Portal, SemWifi, SemServidor, Online };
bool ledAceso(EstadoLed estado, uint32_t agoraMs);

}  // namespace vcn
