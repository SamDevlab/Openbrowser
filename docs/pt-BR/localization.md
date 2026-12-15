# Localização

O núcleo do Openbrowser oferece uma camada de localização independente do motor em `core/localization/localization.h`. Ela não depende de CEF, Chromium, interface gráfica ou rede. Os catálogos iniciais são en-US e pt-BR. A interface desktop adota a localização gradualmente.

## Seleção de idioma

`DetectLocale` consulta as preferências fornecidas pelo chamador e depois o idioma do sistema fornecido. O padrão é en-US. A API não lê o ambiente nem as configurações da plataforma. Tags ignoram maiúsculas e espaços externos e aceitam sublinhado como separador. `pt` e `pt-BR` selecionam pt-BR. Idiomas sem suporte usam en-US.

## Catálogos

Use `Translate(locale, key, arguments)` com chaves estáveis e argumentos nomeados como `{name}`. Uma tradução ausente usa o texto em inglês. Uma chave desconhecida é retornada sem alteração, e um argumento ausente mantém o marcador visível.

Mensagens no plural usam chaves explícitas com os sufixos `.one` e `.other`. `TranslatePlural` escolhe `.one` apenas para a contagem um e fornece o argumento `count`.

`ValidateCatalogs` identifica chaves duplicadas, ausentes ou extras e diferenças nos marcadores. Ao alterar traduções, execute os testes de catálogo, incluindo `openbrowser.localization`. A página Nova aba usa os catálogos locais para textos e rótulos acessíveis. A adoção em outras superfícies continua gradual.

Veja também o [guia canônico](../localization.md).
