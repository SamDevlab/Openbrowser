# Arquitetura do Openbrowser

[English — referência completa](architecture.md) | **Português (Brasil)**

Este resumo acompanha a arquitetura em inglês de 14 de dezembro de 2026.

Este resumo apresenta os limites principais. Em caso de divergência, a [arquitetura em inglês](architecture.md) é a referência canônica.

## Dependências e estado

As dependências apontam para o núcleo. A interface e a orquestração usam tipos de domínio e portas para acessar adaptadores de motor e provedores. O núcleo não inclui cabeçalhos de CEF, Chromium, interface da plataforma ou SDKs de serviços hospedados.

`BrowserSession` controla o conjunto lógico de abas e seus ciclos de vida. Os identificadores pertencem ao Openbrowser. O adaptador mantém os identificadores do motor e devolve eventos normalizados para confirmar navegação e falhas. As abas horizontais e verticais são projeções da mesma sessão. A Focus Queue mantém a ordem de intenção e pode existir sem um renderizador ativo.

## Política e integrações

As capacidades são resolvidas na ordem sessão, origem, workspace, global e negação. Capacidades desconhecidas são negadas. Requisições de rede do navegador precisam de capacidade declarada e motivo inspecionável. Provedores externos ficam atrás de interfaces e serviços hospedados são opcionais.

A persistência preserva o estado de domínio e usa exportação por lista de permissão. Observações de rede e ferramentas de compatibilidade consomem eventos normalizados sem assumir a autoridade do estado do navegador.

## Leitura complementar

- [Arquitetura completa e invariantes](architecture.md)
- [Guia de build](building.pt-BR.md)
- [Roteiro](roadmap.pt-BR.md)
- [Modelo de ameaças](threat-model.md) e [monitor de segurança do motor](engine-security-monitor.md)
