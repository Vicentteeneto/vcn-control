'use strict';
const test = require('node:test'), assert = require('node:assert/strict');
const fs = require('node:fs'), path = require('node:path'), os = require('node:os');
const { spawnSync } = require('node:child_process');

const root = path.resolve(__dirname, '..');
const sketch = path.join(root, 'firmware', 'vcn-control-esp32');
const arquivos = fs.readdirSync(sketch).filter(f => /\.(ino|h|cpp)$/.test(f));
const ler = f => fs.readFileSync(path.join(sketch, f), 'utf8');
const temCompilador = spawnSync('g++', ['--version']).status === 0;

test('regras puras do firmware passam no computador', { skip: !temCompilador && 'g++ indisponível' }, () => {
  const pasta = fs.mkdtempSync(path.join(os.tmpdir(), 'vcn-fw-'));
  try {
    const exe = path.join(pasta, 'teste');
    const c = spawnSync('g++', ['-std=c++17', '-Wall', '-Wextra', '-Werror', '-I', sketch,
      path.join(sketch, 'vcn_logica.cpp'), path.join(root, 'firmware', 'testes', 'teste_logica.cpp'), '-o', exe],
      { encoding: 'utf8' });
    assert.equal(c.status, 0, c.stderr);
    const r = spawnSync(exe, [], { encoding: 'utf8' });
    assert.equal(r.status, 0, r.stderr + r.stdout);
  } finally {
    fs.rmSync(pasta, { recursive: true, force: true });
  }
});

test('firmware não guarda segredos no código', () => {
  for (const f of arquivos) {
    const t = ler(f);
    assert.doesNotMatch(t, /sb_secret_[A-Za-z0-9]/, f + ': chave secreta');
    assert.doesNotMatch(t, /eyJ[A-Za-z0-9_-]{8,}\.eyJ[A-Za-z0-9_-]{8,}/, f + ': JWT no código');
    assert.doesNotMatch(t, /service_role"\s*[:=]/, f + ': papel de serviço');
    assert.doesNotMatch(t, /WiFi\.begin\(\s*"/, f + ': Wi-Fi fixo no código');
    assert.doesNotMatch(t, /\b(password|senha\w*)\s*=\s*"[^"]+"/i, f + ': senha fixa no código');
  }
});

test('URL e chave padrão do firmware são as públicas do app', () => {
  const app = fs.readFileSync(path.join(root, 'assets', 'app.js'), 'utf8');
  const cfg = ler('config.h');
  const url = app.match(/const URL = '([^']+)'/)[1], chave = app.match(/const KEY = '([^']+)'/)[1];
  assert.match(chave, /^sb_publishable_/);
  assert.ok(cfg.includes(`#define VCN_SUPABASE_URL_PADRAO "${url}"`), 'URL diferente da do app');
  assert.ok(cfg.includes(`#define VCN_SUPABASE_CHAVE_PUBLICA_PADRAO "${chave}"`), 'chave diferente da do app');
});

test('firmware consulta a fila só pelas ações que sabe executar', () => {
  const sb = ler('supabase.cpp');
  assert.match(sb, /comandos_pendentes_validos\?select=id,acao"\s*"&acao=in\.\(abrir,fechar,reiniciar_esp32\)&order=criado_em\.asc&limit=1/);
  const logica = ler('vcn_logica.cpp');
  for (const acao of ['abrir', 'fechar', 'reiniciar_esp32']) assert.ok(logica.includes(`"${acao}"`), acao);
});

test('confirmação acontece antes do pulso e nunca é repetida', () => {
  const ino = ler('vcn-control-esp32.ino');
  const corpo = ino.slice(ino.indexOf('executarComando(const Comando &c) {'), ino.indexOf('static void consultarFila'));
  assert.ok(corpo.length > 100, 'executarComando não encontrado');
  assert.ok(corpo.indexOf('supabase.reivindicar(c)') < corpo.indexOf('pulsarRele('), 'pulso antes da confirmação');
  assert.ok(corpo.indexOf('supabase.reivindicar(c)') < corpo.indexOf('reiniciar("pedido do painel")'), 'reinício antes da confirmação');
  assert.match(ler('vcn_logica.cpp'), /&executado=eq\.false/);
});

test('relés ficam em repouso antes de qualquer outra inicialização', () => {
  const ino = ler('vcn-control-esp32.ino');
  const setup = ino.slice(ino.indexOf('void setup()'));
  assert.match(setup, /^void setup\(\) \{\s*iniciarHardware\(\);/);
});
