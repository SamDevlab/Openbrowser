# Medição de desempenho

Uma medição precisa de uma carga reproduzível e de contexto. O Openbrowser possui testes locais e verificações de funcionamento. Um teste funcional aprovado, sozinho, não mede desempenho.

## Preparação

Compile em Release com o mesmo compilador, opções e versão do CEF em cada comparação. Registre commit, plataforma, hardware, modo de energia, configuração e carga. Use um perfil de teste limpo e arquivos locais. Evite dados pessoais de navegação.

As verificações de [produto Windows](../release-process.md) e de [comparação entre navegadores](../m8.1-real-browser-differential.md) descrevem cargas funcionais e condições de encerramento. Use a mesma carga e configuração para coletar tempos. Exija encerramento limpo antes de aceitar uma execução.

## Resultados

Repita a carga após um aquecimento e informe a quantidade de amostras, a mediana e a dispersão. Separe inicialização e navegação e registre falhas ou tempos esgotados. Compare configurações equivalentes e mantenha os metadados das execuções. Os fluxos atuais de testes não definem um orçamento de desempenho para releases.

O [Network Lab](../developer-network-inspector.md) oferece observações de requisições do navegador. Exportações podem conter dados sensíveis. Revise e higienize os arquivos antes de compartilhá-los.

Veja também o [guia canônico](../benchmarking.md).
