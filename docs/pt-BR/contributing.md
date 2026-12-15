# Guia de contribuição

Contribuições são bem-vindas. Leia o [guia canônico](../../CONTRIBUTING.md), o [Código de Conduta](../../CODE_OF_CONDUCT.md) e a [governança](../community-governance.md).

## Preparação

Instale CMake 3.24 ou superior e um compilador C++20. Na raiz do repositório, execute

```text
cmake -S . -B build -DOPENBROWSER_BUILD_TESTS=ON
cmake --build build --config Release
ctest --test-dir build --build-config Release --output-on-failure
```

O desktop exige a distribuição CEF exata indicada no [guia de configuração](../cef-bootstrap.md). Extraia-a fora do repositório.

## Fluxo de trabalho

1. Procure issues existentes e discuta o escopo de mudanças maiores.
2. Preserve os limites entre núcleo, adaptadores e provedores. Use testes negativos para mudanças de segurança e privacidade.
3. Envie um pull request com a motivação, os testes executados e as limitações conhecidas.
4. Para traduções, mantenha chaves e marcadores equivalentes conforme o [guia de localização](localization.md).

Para relatar vulnerabilidades, siga a [política de segurança](../../SECURITY.md). O [guia canônico em inglês](../../CONTRIBUTING.md) contém as regras de arquitetura e revisão.
