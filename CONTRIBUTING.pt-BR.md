# Como contribuir com o Openbrowser

[English](CONTRIBUTING.md) | **Português (Brasil)**

> Esta é a tradução em português do Brasil do [`CONTRIBUTING.md`](CONTRIBUTING.md). Em caso de divergência, a versão em inglês é a referência oficial.

O Openbrowser está na fase de bootstrap da arquitetura. Mudanças pequenas que preservam limites explícitos são preferíveis a grandes adições de funcionalidades que dificultem a substituição futura do motor ou dos provedores.

## Idioma

O inglês é o idioma canônico de engenharia do projeto. Escreva código, comentários, mensagens de commit, issues, pull requests e documentação técnica em inglês. Você pode conversar em português nas discussões, mas o título e a descrição final de uma issue ou pull request devem estar em inglês.

O inglês (en-US) e o português do Brasil (pt-BR) são idiomas de produto de primeira classe. Textos visíveis ao usuário e traduções seguem as regras de [`docs/localization.md`](docs/localization.md) (em inglês).

## Revisão e publicação

Use os modelos de issue e pull request para registrar escopo, evidências e
verificações pendentes. Para lançamentos, siga a
[política de publicação](docs/publication-policy.md) e o
[processo de lançamento](docs/release-process.md), disponíveis em inglês.

## Compilar e testar

Consulte o [guia de build](docs/building.pt-BR.md) para ver os pré-requisitos, a configuração desktop e as verificações de integridade.

```bash
cmake -S . -B build -DOPENBROWSER_BUILD_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

## Regras de arquitetura

Antes de fazer merge de uma mudança, verifique:

1. O código do núcleo não importa cabeçalhos do Chromium, do CEF nem de interface da plataforma.
2. Toda nova requisição de rede feita pelo próprio navegador tem uma capacidade declarada e um motivo inspecionável.
3. Serviços hospedados ficam atrás de interfaces e não são necessários para a correção do estado local.
4. Configurações exportadas usam listas de permissão, em vez de tentar bloquear cada segredo possível.
5. A semântica da Focus Queue continua independente do layout visual de abas verticais.
6. Identificadores de renderer/worker não se tornam identificadores estáveis de domínio.
7. Mudanças de comportamento de segurança ou privacidade incluem testes negativos, e não apenas testes do caminho feliz.

## Estilo de código

- C++20 no núcleo atual.
- Mantenha os cabeçalhos enxutos e as dependências explícitas.
- Prefira tipos de valor/domínio a handles brutos de renderer/provedor.
- Trate avisos do compilador como defeitos no código alterado.
- Adicione testes para novos invariantes.

## Decisões de arquitetura

Mudanças relevantes na escolha do motor, na autoridade de persistência, na precedência de capacidades, na confiança da sincronização ou no isolamento de processos devem adicionar ou substituir um ADR em `docs/adr/`.

## Traduções

- Para traduzir documentação, mantenha o arquivo traduzido ao lado do original com o sufixo `.pt-BR.md` e inclua o link de idioma no topo dos dois arquivos.
- Atualize a tradução, ou marque-a explicitamente como desatualizada, quando o original em inglês mudar de forma relevante.
- Use as convenções do português do Brasil (por exemplo *aba*, *baixar*, *configurações*, *favoritos*) e não traduza nomes de produto como *Openbrowser*, *Aura*, *Network Lab* e *Focus Queue*.
