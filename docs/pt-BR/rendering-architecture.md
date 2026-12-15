# Arquitetura de renderização

O navegador desktop distribuído renderiza conteúdo web pelo adaptador CEF/Chromium. O núcleo do Openbrowser controla o estado do navegador e se comunica pelo contrato do motor. O renderizador experimental separado aceita arquivos HTML locais de teste.

## Limite do desktop

O adaptador em `apps/desktop/` hospeda as visualizações CEF e traduz callbacks em eventos do Openbrowser. Os IDs lógicos das abas pertencem ao núcleo. Consulte a [arquitetura](../architecture.md) e o [guia do motor](engine-development.md) para conhecer as responsabilidades e regras de eventos.

## Renderizador experimental

O protótipo em `src/experimental_renderer/` separa análise de HTML, cálculo de CSS, layout e pintura. O layout limitado suporta blocos, texto em linha e uma linha flexível. Imagens e fontes locais são opcionais. Os guias de [parser e CSS](../experimental-parser-css.md) e de [renderização](../experimental-rendering-v2.md) descrevem limites e comandos de compilação.

O [experimento opcional de JavaScript](../experimental-runtime.md) executa scripts locais fornecidos explicitamente com DOM restrito e execução limitada. Ele não oferece acesso à rede ou a arquivos por meio de bindings. O renderizador não carrega recursos remotos.

Compile as demonstrações e os testes isolados pelos guias indicados. Ao ampliar o renderizador, adicione um arquivo local de teste e verifique a geometria ou os pixels. Mantenha os experimentos separados do adaptador CEF até qualificar seus contratos e limites de segurança.
