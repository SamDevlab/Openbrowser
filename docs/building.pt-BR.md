# Como compilar o Openbrowser

[English](building.md) | **Português (Brasil)**

Esta tradução acompanha a edição de 14 de dezembro de 2026 do [guia em inglês](building.md).

Execute os comandos na raiz do repositório. A compilação padrão cobre o núcleo independente do motor. A versão desktop também precisa da distribuição Standard do CEF na versão fixada.

## Pré-requisitos

- CMake 3.24 ou posterior e um compilador C++20 com as ferramentas de build da plataforma.
- Para o aplicativo desktop, a distribuição Standard do CEF correspondente à plataforma. Consulte o [guia do CEF](cef-bootstrap.md) para verificar a versão e a integridade.

## Núcleo e testes

```sh
cmake -S . -B build -DOPENBROWSER_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build --build-config Release --output-on-failure
```

A opção de configuração seleciona Release em geradores de configuração única. As opções de compilação e teste selecionam essa configuração em geradores multiconfiguração.

## Aplicativo desktop

Consulte a versão exata em [OpenbrowserCEF.cmake](../cmake/OpenbrowserCEF.cmake). Obtenha a distribuição Standard correspondente nos [builds oficiais do CEF](https://cef-builds.spotifycdn.com/index.html), confira o checksum publicado e os [checksums fixados](../third_party/cef/checksums.sha1), depois extraia o arquivo fora do repositório. Substitua `/absolute/path/to/cef` pela pasta extraída que contém `include/cef_version.h`.

Para os arquivos fixados de Linux x64 e Windows x64, calcule o SHA-1 antes da extração e compare com a entrada do arquivo exato nos checksums fixados. Substitua o caminho de exemplo pelo arquivo baixado.

```sh
sha1sum /path/to/cef_archive.tar.bz2
```

```powershell
Get-FileHash C:/path/to/cef_archive.tar.bz2 -Algorithm SHA1
```

```sh
cmake -S . -B build-desktop -DOPENBROWSER_BUILD_DESKTOP=ON -DCEF_ROOT=/absolute/path/to/cef -DCMAKE_BUILD_TYPE=Release
cmake --build build-desktop --config Release --parallel
ctest --test-dir build-desktop --build-config Release --output-on-failure
```

No Windows, um caminho entre aspas como `-DCEF_ROOT=C:/dev/cef_binary` também funciona. O CMake verifica a versão e os avisos obrigatórios. Builds comuns nunca baixam o CEF automaticamente.

## Qual build está sendo usada?

Uma build local reflete o commit selecionado e suas dependências. O [processo de lançamento](release-process.md) descreve os pacotes publicados para Windows x64 e seus checksums SHA-256. Consulte o [roteiro](roadmap.pt-BR.md) para distinguir lançamentos, main e branches experimentais. Leia o [aviso sobre o motor](engine-security-monitor.md) antes de usar qualquer build.
