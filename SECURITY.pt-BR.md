# Política de segurança

[English — referência oficial](SECURITY.md) | **Português (Brasil)**

Este resumo acompanha a edição de 14 de dezembro de 2026 da [política em inglês](SECURITY.md). Em caso de divergência, consulte a versão em inglês.

O Openbrowser é experimental e ainda não é adequado para sessões de alto risco ou muito sensíveis. A versão 0.3.x recebe correções de segurança. A versão 0.2.x recebe suporte conforme a disponibilidade, e a 0.1.x não recebe suporte. As correções devem priorizar a versão publicada mais recente e a branch `main`.

## Atualização do motor

A versão fixada do CEF está atrás do canal estável. Até a atualização revisada do motor, evite navegar em sites não confiáveis com contas sensíveis conectadas. Consulte o [monitor de segurança do motor](docs/engine-security-monitor.md).

## Relatar uma vulnerabilidade

Use o recurso de relatórios privados de vulnerabilidades ou de avisos de segurança do GitHub para este repositório, quando disponível. Evite publicar detalhes de exploração enquanto houver uma vulnerabilidade prática sem correção.

Inclua a versão ou o commit afetado, o sistema operacional, os passos de reprodução, o limite de segurança esperado, o impacto observado e se o problema ocorre no pacote Windows, em uma build local ou em ambos. Remova credenciais, cookies, tokens e dados privados de navegação.
