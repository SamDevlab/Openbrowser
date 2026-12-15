# Roteiro

[English](roadmap.md) | **Português (Brasil)**

Esta tradução acompanha a edição de 14 de dezembro de 2026 do [roteiro em inglês](roadmap.md).

Este roteiro descreve prioridades de engenharia. Ele não define datas de lançamento nem considera trabalho em branches abertas como publicado.

## Lançamento e desenvolvimento

- **Lançamento publicado** — As notas da v0.3.0 descrevem o produto Windows x64 da tag. Verifique os pacotes baixados pelo procedimento SHA-256 no [processo de lançamento](release-process.md). Consulte as [notas da v0.3.0](release-notes-v0.3.0.md).
- **Main** — A branch de integração contém mudanças incorporadas desde o lançamento. Compile o commit desejado com o [guia de build](building.pt-BR.md) e consulte o [histórico de implementação](implementation-progress.md).
- **Branches experimentais** — O trabalho pode estar incompleto ou ainda não incorporado. Avalie seus testes e a revisão antes de utilizá-lo. O artefato da tag representa o lançamento publicado.

## Prioridades de engenharia

1. **Atualização e segurança do motor.** Acompanhar CEF e Chrome estáveis separadamente, revisar atualizações da versão fixada e validar os testes de desktop e produto. O [monitor do motor](engine-security-monitor.md) explica a política e as limitações atuais.
2. **Localização.** Manter a documentação em inglês e português do Brasil e desenvolver a camada de localização do produto com fallback determinístico e textos acessíveis. A [política de localização](localization.md) registra o estado atual. A documentação traduzida não indica que a interface do navegador esteja traduzida.
3. **Arquitetura do navegador.** Preservar os limites de sessão, capacidades e provedores independentes do motor enquanto se aprimoram a interação nativa e a acessibilidade. Consulte a [arquitetura](architecture.pt-BR.md) e as [decisões](adr/).
4. **Compatibilidade e observabilidade.** Continuar validando observações de rede normalizadas e testes de compatibilidade, mantendo as ferramentas de desenvolvimento fora da autoridade do domínio. Consulte [compatibilidade web](web-compatibility.md) e o [guia do Network Lab](developer-network-inspector.md).

Use o rastreador de issues e as mudanças revisadas para consultar o escopo e os critérios de aceitação atuais. O [histórico de implementação](implementation-progress.md) registra trabalhos anteriores e não serve como lista de lançamento.
