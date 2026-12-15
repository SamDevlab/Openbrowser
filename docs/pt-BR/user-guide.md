# Guia do usuário

O Openbrowser está em pré-alfa. A versão desktop publicada é para Windows x64 e ainda não é adequada para navegação sensível. Consulte a [página de releases](https://github.com/SamDevlab/Openbrowser/releases) para obter a versão e as instruções atuais.

## Instalação

Baixe o ZIP e o arquivo SHA-256 da mesma versão. No PowerShell, use `Get-FileHash <arquivo.zip> -Algorithm SHA256` e compare o resultado com o arquivo publicado. Extraia o ZIP e execute `openbrowser.exe` no diretório extraído.

## Uso

- Digite um endereço ou uma pesquisa na barra de endereços. Use Ctrl+F para localizar texto e Ctrl+H para abrir o histórico.
- Use os espaços de trabalho para organizar abas. O modo privado usa um contexto temporário e suprime gravações de histórico e sessão.
- O Centro de personalização reúne opções de aparência e da página Nova aba.
- Revise permissões por site e a pasta de downloads nas configurações.
- O Network Lab mostra observações locais de rede. Revise os dados antes de compartilhar uma exportação.

## Ajuda

Relate problemas comuns no [rastreador de issues](https://github.com/SamDevlab/Openbrowser/issues). Para vulnerabilidades, siga a [política de segurança](../../SECURITY.md) e evite publicar detalhes sensíveis.

O [README em inglês](../../README.md) é a referência canônica para recursos, limitações e compilação.
