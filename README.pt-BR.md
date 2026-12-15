# Openbrowser

[![Core CI](https://github.com/SamDevlab/Openbrowser/actions/workflows/ci.yml/badge.svg)](https://github.com/SamDevlab/Openbrowser/actions/workflows/ci.yml)
[![CEF Desktop Smoke](https://github.com/SamDevlab/Openbrowser/actions/workflows/cef-smoke.yml/badge.svg)](https://github.com/SamDevlab/Openbrowser/actions/workflows/cef-smoke.yml)
[![Windows Package](https://github.com/SamDevlab/Openbrowser/actions/workflows/windows-package.yml/badge.svg)](https://github.com/SamDevlab/Openbrowser/actions/workflows/windows-package.yml)

[English](README.md) | **Português (Brasil)**

> Esta é a tradução em português do Brasil do [`README.md`](README.md). Em caso de divergência, a versão em inglês é a referência oficial.

O Openbrowser é um navegador desktop experimental e de código aberto, com foco em **controle local, privacidade por arquitetura, gerenciamento intencional de abas, observabilidade nativa para desenvolvedores e limites substituíveis para o motor de navegação**.

Ele usa o Chromium por meio de um adaptador do Chromium Embedded Framework (CEF) com versão fixada, enquanto mantém abas, sessões, espaços de trabalho, política de privacidade, transferências, estado de foco, regras de compatibilidade e observações do próprio navegador em camadas C++ controladas pelo Openbrowser.

> **Status: pré-alfa / endurecimento ativo do produto.** O Openbrowser tem uma versão pública para Windows x64 e uma interface nativa de navegador funcional, mas **ainda não é um navegador endurecido em segurança para uso diário**. Não confie nele para sessões de navegação sensíveis.

> **Aviso sobre a atualização do motor.** O motor fixado (CEF 152 / Chromium 152.0.7977.83) está atrás das versões estáveis atuais do CEF e do Chrome e não inclui as correções de segurança do Chromium publicadas depois dessa versão. Até que a atualização do motor seja concluída, considere todas as builds do Openbrowser, incluindo a v0.3.0, inadequadas para navegar em sites não confiáveis enquanto você estiver conectado a contas sensíveis. Consulte [`docs/engine-security-monitor.md`](docs/engine-security-monitor.md) (em inglês).

> **Idioma da interface.** Inglês e português do Brasil são idiomas de primeira classe. A localização cobre várias superfícies do navegador e a verificação visual e de acessibilidade continua em andamento. Consulte [`docs/localization.md`](docs/localization.md) (em inglês).

## Download

A versão empacotada atual é a **[Openbrowser v0.3.0](https://github.com/SamDevlab/Openbrowser/releases/tag/v0.3.0)** para Windows x64.

Arquivos da versão:

- `Openbrowser-0.3.0-windows-x64.zip`
- `Openbrowser-0.3.0-windows-x64.zip.sha256`

Confira o ZIP baixado com o arquivo `.sha256` publicado antes de executá-lo. No PowerShell:

```powershell
Get-FileHash .\Openbrowser-0.3.0-windows-x64.zip -Algorithm SHA256
Get-Content .\Openbrowser-0.3.0-windows-x64.zip.sha256
```

Os hashes precisam ser iguais. Depois, extraia o ZIP e execute `openbrowser.exe` a partir da pasta extraída.

> A v0.3.0 é a primeira versão do **Project Aura**, centrada em uma interface retrátil, personalização, espaços de trabalho visuais, Focus e uma identidade do Openbrowser mais reconhecível. Ela continua experimental/pré-alfa e não é um navegador endurecido em segurança para uso diário.

## O que já funciona

A branch `main` atual inclui um navegador nativo em CEF Views com:

- navegação em abas com Voltar, Avançar, Recarregar, navegação pela barra de endereços e restauração de sessão;
- interface **Project Aura** com barra lateral retrátil compacta/expandida, pensada para devolver espaço ao conteúdo web;
- **Nova Aba 2.0** com estilo Aura apenas local, acesso rápido responsivo, módulos opcionais e tratamentos de papel de parede;
- uma **Central de Personalização** persistente para tema, cor de destaque, padrões da barra lateral, papel de parede da Nova Aba e visibilidade dos módulos;
- **espaços de trabalho visuais** com identidade persistente de glifo/cor e troca direta pela barra lateral Aura;
- uma **experiência de foco Aura** que recolhe a interface secundária durante um sprint e mantém um cronômetro compacto da sessão ativa;
- foco visível pelo teclado, tratamento de movimento reduzido e nomes/estados de acessibilidade explícitos nos principais controles Aura;
- resolução de pesquisa/endereço feita pelo próprio navegador;
- Localizar na Página nativo, com destaque das ocorrências em tempo real, navegação anterior/próxima e contagem de ocorrências;
- controles de zoom por aba de 25% a 500%;
- atalhos padrão de navegador, incluindo `Ctrl+F`, `Ctrl+H`, `Ctrl+-`, `Ctrl++`, `Ctrl+0` e `F5`;
- Configurações nativas para comportamento de inicialização, mecanismo de pesquisa, página inicial, pasta de downloads e preferências de aparência Aura;
- histórico de navegação e favoritos persistentes, além de uma biblioteca nativa de Histórico e Favoritos;
- navegação ciente de espaços de trabalho, com contextos de requisição CEF isolados;
- navegação privada com contextos de requisição efêmeros e supressão da persistência de histórico/sessão;
- solicitações de permissão por site e inspeção/redefinição de permissões por origem;
- downloads com acompanhamento de pausar/retomar/cancelar e verificações de segurança do destino;
- Focus Queue e ferramentas de sessão de foco;
- filtragem de conteúdo com as formas de regra mais comuns do EasyList / Adblock Plus;
- uma paleta de comandos e ações do próprio navegador;
- um Network Lab nativo para inspeção de requisições, rastreamento de decisões, exportação HAR e gravação `.obtrace`;
- um Web Compatibility Differential Harness determinístico que executa o **Openbrowser real contra o Chromium 152 fixado** em um corpus local de 10 cenários e mantém incompatibilidades separadas de falhas, timeouts e problemas de ciclo de vida;
- uma etapa fixada de **smoke do Web Platform Tests** upstream, com revisões/hashes exatos de WPT, Chrome e ChromeDriver e saída `wptreport` legível por máquina.

Os tipos de CEF/Chromium ficam isolados no adaptador desktop em `apps/desktop/`; o núcleo em `src/core/` continua independente do motor.

## Por que o Openbrowser

O Openbrowser é construído sobre algumas regras inegociáveis:

- **Local por padrão.** O estado essencial de navegação não exige conta nem serviço hospedado pelo projeto.
- **Estado do navegador independente do motor.** O Chromium/CEF é um adaptador, não o dono do modelo de domínio da aplicação.
- **Tráfego de saída explícito do navegador.** O comportamento de rede iniciado pelo navegador é representado por capacidades declaradas, e não por chamadas ocultas a serviços.
- **Política de capacidades negada por padrão.** Capacidades desconhecidas não passam a ser permitidas só porque um novo componente foi vinculado.
- **Provedores substituíveis.** Sincronização, filtros, atualizações, DNS e futuros serviços hospedados ficam atrás de portas/interfaces.
- **Comportamento de privacidade observável.** A filtragem e a atividade de rede do próprio navegador devem poder ser inspecionadas localmente.
- **Compatibilidade medida.** Mitigações específicas por site são registros explícitos e delimitados, e não exceções globais silenciosas.
- **Exportações conservadoras.** Diagnósticos não devem vazar silenciosamente credenciais, cookies, tokens ou dados do cofre.

## Arquitetura

```text
+----------------------------+
|     Desktop UI / CEF       |
| chrome, tabs, panels       |
+-------------+--------------+
              |
              | application commands
              v
+-------------+--------------+
|       BrowserSession       |
| tab lifecycle / intent     |
+-------------+--------------+
              |
              v
+-------------+--------------+
|      Openbrowser Core      |
| focus / policy / history   |
| bookmarks / transfers      |
| profiles / sync / compat   |
+------+---------------+-----+
       |               |
       | provider port | engine port
       v               v
+------+-------+   +---+----------------+
|  Providers   |   | Engine Adapter     |
| local/self   |   | CEF -> Chromium    |
| hosted opt.  |   | replaceable later  |
+--------------+   +---------+-----------+
                            |
                            | normalized observations
                            v
                  +---------+-----------+
                  | Network / Compat    |
                  | traces + diagnostics|
                  +---------------------+
```

A regra de dependência é simples: **as dependências apontam para dentro**. Chromium, CEF, tipos de interface da plataforma e SDKs de serviços hospedados não pertencem ao núcleo de domínio.

Consulte [`docs/architecture.md`](docs/architecture.md) (em inglês) para ver os limites e invariantes em detalhe.
O [resumo da arquitetura](docs/architecture.pt-BR.md) e o [roteiro](docs/roadmap.pt-BR.md) apresentam os limites e as prioridades de desenvolvimento.

## Subsistemas principais

### Abas, sessões, foco e espaços de trabalho

O `BrowserSession` é dono do estado lógico das abas, independentemente dos handles do CEF. O comportamento atual inclui transições determinísticas entre ativo e segundo plano, reabertura de abas fechadas, contratos de suspender/retomar/descartar, ordenação da Focus Queue, metadados de espaços de trabalho, snapshots de sessão versionados, recuperação após falhas e contextos de requisição CEF por espaço de trabalho.

### Privacidade e capacidades

A `CapabilityPolicy`, independente do motor, aceita escopo global, por espaço de trabalho, por origem e por sessão. O adaptador desktop aplica a política de navegação/recursos e exibe solicitações interativas de permissão por site. Sessões privadas usam contextos dedicados em memória e suprimem gravações persistentes de histórico/sessão.

### Histórico, favoritos e sincronização local

Histórico e favoritos são persistidos localmente por gerenciadores do próprio navegador. O projeto também contém a abstração `SyncPort` e o `LocalFilesystemSyncProvider`, com registros versionados e tratamento de conflitos. A sincronização hospedada entre vários dispositivos não é exigida pelo núcleo do navegador e não foi implementada como serviço obrigatório.

### Downloads e segurança de arquivos

Os downloads do CEF passam pela camada de transferências do Openbrowser. A implementação atual acompanha ciclo de vida e progresso, permite pausar/retomar/cancelar, restringe destinos por meio do `FileBroker`, higieniza nomes de arquivo, evita colisões e classifica riscos básicos de executáveis/scripts.

### Filtragem de conteúdo

A pilha de filtragem oferece avaliação nativa de permitir/bloquear, listas de domínios permitidos, as formas mais comuns de regra do EasyList/Adblock Plus, regras de exceção, modificadores de recurso, categorias de rastreadores e registro de decisões correlacionado com as observações do Network Lab.

### Network Lab nativo

O Network Lab é observabilidade para desenvolvedores nativa do navegador, e não uma extensão. Hoje ele expõe eventos do ciclo de vida das requisições, cabeçalhos, prévias limitadas de POST, total de bytes transferidos, decisões de filtragem, atribuição de requisição/conexão, exportação HAR 1.2 e exportação/gravação versionada `.obtrace` com redação de cabeçalhos sensíveis.

Metadados detalhados de TLS que não podem ser obtidos de forma verdadeira a partir dos callbacks HTTP padrão do CEF ficam intencionalmente vazios até que uma telemetria de transporte mais profunda seja integrada.

### Compatibilidade web

O M8.1 executa cenários locais determinísticos tanto no Openbrowser real quanto em uma referência fixada do Chromium 152, comparando observações normalizadas de navegador/página e exigindo do Openbrowser `exit code == 0` e `clean_shutdown: true` persistido. O corpus atual, do tamanho de um PR, contém 10 cenários.

O M8.2 adiciona uma etapa estrita e fixada de smoke do WPT com evidências de DOM, Encoding, URLSearchParams e Web Storage. Hoje o WPT é executado contra o ambiente de referência do Chromium fixado; a execução direta do Openbrowser pelo `wptrunner` continua sendo um limite de adaptador futuro.

Consulte [`docs/web-compatibility.md`](docs/web-compatibility.md), [`docs/m8.1-real-browser-differential.md`](docs/m8.1-real-browser-differential.md) e [`docs/m8.2-wpt-smoke.md`](docs/m8.2-wpt-smoke.md) (em inglês).

## Tecnologia

### Núcleo

- C++20
- CMake 3.24+
- CTest

### Adaptador do motor desktop

A build desktop está fixada em:

```text
CEF 152.0.6+g708dc14+chromium-152.0.7977.83
Chromium 152.0.7977.83
```

O CEF não é incluído no repositório, e as builds comuns do núcleo não baixam binários do motor de navegação.

## Compilar e testar o núcleo

O [guia de build](docs/building.pt-BR.md) cobre a compilação reproduzível do núcleo e do aplicativo desktop.

Requisitos:

- CMake 3.24+
- um compilador C++20

```bash
cmake -S . -B build -DOPENBROWSER_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build --build-config Release --output-on-failure
```

## Compilar a interface desktop com CEF

Obtenha a **CEF Standard Distribution exata e fixada** para a sua plataforma e extraia-a fora do repositório. Em seguida, aponte `CEF_ROOT` para essa pasta.

Exemplo:

```bash
cmake -S . -B build-desktop \
  -DOPENBROWSER_BUILD_DESKTOP=ON \
  -DCEF_ROOT=/path/to/cef \
  -DCMAKE_BUILD_TYPE=Release

cmake --build build-desktop --config Release --parallel
```

O alvo desktop falha intencionalmente na configuração se a versão fixada do CEF estiver errada, em vez de compilar silenciosamente contra uma versão não verificada do motor.

## Garantias de CI e de versão

O Openbrowser usa várias camadas de validação:

1. **Core CI** valida o código independente do motor em Linux, Windows e macOS e publica um `CI Gate` sempre presente para pull requests direcionados à `main`.
2. **CEF Desktop Smoke** compila o adaptador desktop real do CEF contra a distribuição fixada.
3. **Windows Package / Product Smoke** gera o artefato portátil para Windows, extrai exatamente esse ZIP, abre o navegador empacotado, faz navegação local real, valida a persistência/restauração da sessão e verifica o encerramento limpo.
4. **Web Compatibility Differential** executa o Openbrowser real contra a referência fixada do Chromium em cenários locais determinísticos.
5. **WPT Smoke** verifica o ambiente fixado de testes de padrões WPT/Chromium e falha diante de resultados inesperados.

As versões disparadas por tag publicam **o mesmo artefato que passou no Product Smoke**, em vez de recompilar um binário separado. Consulte [`docs/release-process.md`](docs/release-process.md) (em inglês).

## Limitações conhecidas

O Openbrowser ainda é experimental. As limitações atuais incluem:

- o Windows x64 é o único pacote desktop publicado;
- o empacotamento desktop para macOS não está habilitado;
- a distribuição desktop para Linux e o endurecimento do sandbox não estão qualificados para versão;
- o navegador não está endurecido em segurança para uso diário sensível;
- o sistema de compatibilidade já inclui a execução diferencial real Openbrowser-vs-Chromium e uma etapa fixada de smoke do WPT, mas a integração direta do Openbrowser com o `wptrunner`, uma cobertura ampla do WPT, reftests de renderização e um corpus determinístico de sites mais amplo ainda não foram implementados;
- a telemetria profunda de TLS/transporte continua incompleta sem uma fonte de observação de nível mais baixo;
- a sincronização hospedada entre vários dispositivos não foi implementada;
- transferências BitTorrent / `magnet:` não foram implementadas;
- os artefatos para Windows têm a integridade verificada por SHA-256, mas ainda não são documentados como binários de versão assinados com Authenticode;
- a localização em inglês e português do Brasil (pt-BR) cobre várias superfícies, com verificação visual e de acessibilidade ainda em andamento (consulte [`docs/localization.md`](docs/localization.md));
- a versão fixada do CEF/Chromium está atrás da versão estável atual do motor (consulte o aviso sobre a atualização do motor acima).

## Estrutura do projeto

```text
apps/desktop/        Interface nativa em CEF Views e adaptador do motor
src/core/            Domínio e políticas do navegador, independentes do motor
src/engine/          Portas/eventos do motor de navegação
src/devtools/network/ Modelos, rastreamento, diagnósticos e exportações do Network Lab
tests/               Entradas de testes do núcleo, integração, compatibilidade e smoke do WPT
docs/                Arquitetura, compatibilidade, marcos e processo de versão
.github/workflows/   CI do núcleo, CEF, empacotamento, compatibilidade e WPT
scripts/             Ferramentas de empacotamento, product smoke, compatibilidade e execução de referência
```

## Contribuição

Consulte o [guia de contribuição em português](CONTRIBUTING.pt-BR.md). Issues, pull requests, mensagens de commit e comentários de código são escritos em inglês, que é o idioma canônico de engenharia do projeto.

## Licença

O Openbrowser é licenciado sob a [Mozilla Public License 2.0](LICENSE).

O CEF/Chromium e os componentes de terceiros incluídos no runtime continuam sujeitos às suas respectivas licenças e avisos.
