# Desenvolvimento do motor

O Openbrowser controla a identidade das abas, a intenção de navegação, as políticas de espaço de trabalho e o estado da sessão. O adaptador desktop traduz callbacks do CEF em eventos do motor. O núcleo pode ser compilado e testado sem CEF.

## Limites

- `src/engine/browser_engine.h` define comandos de ciclo de vida das abas e navegação.
- `src/engine/browser_engine_events.h` define eventos normalizados de navegação, título e falha.
- `apps/desktop/cef_browser_engine.cpp` e os arquivos associados implementam o adaptador CEF.
- `tests/fakes/fake_browser_engine.h` registra comandos e emite eventos nos testes do núcleo.

Mantenha os identificadores do CEF e os tipos da interface no adaptador. Um comando de navegação expressa uma intenção. O evento de confirmação informa o resultado observado. Preserve os IDs de aba do Openbrowser e documente a sequência e a thread dos callbacks ao adicionar eventos.

## Desenvolvimento e verificação

1. Compile o núcleo seguindo o [README](../../README.md#build-and-test-the-core).
2. Adicione testes com o motor falso para ordenação de comandos, falhas e eventos tardios quando aplicável.
3. Para mudanças no adaptador, siga a [configuração do CEF](../cef-bootstrap.md) com a distribuição exata fora do repositório.
4. Execute os testes de desktop e compatibilidade pertinentes no CI. Testes do núcleo não comprovam o comportamento do desktop.

Mudanças de responsabilidade ou precedência de políticas devem incluir uma [decisão arquitetural](../adr/0001-engine-boundary.md). Mudanças de segurança também precisam de testes negativos e devem seguir a [política de segurança](../../SECURITY.md).
