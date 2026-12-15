# Arquitetura de renderização

O navegador desktop distribuído renderiza conteúdo web pelo adaptador CEF/Chromium. O núcleo do Openbrowser controla o estado do navegador e se comunica pelo contrato do motor. O renderizador experimental separado aceita arquivos HTML locais de teste.

## Limite do desktop

O adaptador em `apps/desktop/` hospeda as visualizações CEF e traduz callbacks em eventos do Openbrowser. Os IDs lógicos das abas pertencem ao núcleo. Consulte a [arquitetura](../architecture.md) e o [guia do motor](engine-development.md) para conhecer as responsabilidades e regras de eventos.

## Renderizador experimental

O protótipo em `src/experimental_renderer/` analisa HTML, calcula um subconjunto de CSS, dispõe blocos e produz uma lista de desenho para rasterização determinística em PPM. O [guia do renderizador](../experimental-renderer.md) descreve o subconjunto e a avaliação de componentes. Ele não executa scripts de páginas nem carrega recursos remotos.

Compile a demonstração e os testes isolados pelos comandos do guia. Ao ampliar o renderizador, adicione um arquivo local de teste e verifique a geometria ou os pixels. Mantenha os experimentos separados do adaptador CEF até qualificar seus contratos e limites de segurança.
