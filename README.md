# Auditoria de hardware — Arquitetura de Computadores II

Dois experimentos em C++17, sem bibliotecas de terceiros: acesso por linhas e colunas a uma matriz contígua e E/S sequencial com buffers de 64 bytes e 1 MiB. Cada configuração é medida três vezes na mesma execução. Os tempos são obtidos com `steady_clock`.

## 1. Antes de executar

Use a mesma máquina física nos dois testes. Não use WSL, máquina virtual, unidade de rede, pasta sincronizada ou disco RAM. Salve os fontes em uma pasta local do disco auditado, por exemplo `C:\Arquitetura2`. Deixe pelo menos 2 GB livres no disco e RAM disponível suficiente para a matriz (pelo menos 2 vezes a L3, com folga). Desative a suspensão durante o teste, conecte o notebook à tomada, feche programas pesados e mantenha as mesmas configurações de energia. Não desative antivírus nem altere parâmetros de segurança. Evite volumes com compressão/deduplicação. Registre SO, compilador e condições reais.

## 2. Hardware: Windows

Baixe [CPU-Z](https://www.cpuid.com/softwares/cpu-z.html), [HWiNFO](https://www.hwinfo.com/download/) e [CrystalDiskInfo](https://crystalmark.info/en/download/) pelos sites oficiais. Use `Win + Shift + S` para capturar cada tela e salve os arquivos.

| Print | Tela e dados a registrar |
|---|---|
| 01_cpu.png | CPU-Z, aba CPU: Name/Specification, Instructions, Cores, Threads. Se houver núcleos híbridos, confira a topologia no HWiNFO. |
| 02_cache.png | CPU-Z, aba Caches: L1 Data, L1 Instruction, L2, L3, número de instâncias e tamanhos. Confirme compartilhamento no HWiNFO/ficha técnica do modelo quando necessário; nem toda L2 é privada. |
| 03_ram.png | CPU-Z, aba Memory: Type, Channel #, DRAM Frequency, Size. HWiNFO pode complementar largura de barramento e taxa efetiva. |
| 04_ssd.png | CrystalDiskInfo: selecione o disco que contém a pasta dos testes. Mostre modelo, Interface, Transfer Mode e letra da unidade. O formato é atual \| suportado. Confirme no HWiNFO se não aparecer. |

Para DDR, se a ferramenta indicar clock DRAM de 1600 MHz, a taxa efetiva é 3200 MT/s. Se já indicar MT/s, não duplique. Em DDR5, 2 x 32 bits pode ser apenas um canal de 64 bits agregado; some as larguras de dados efetivamente ativas, sem contar ECC. Não confunda slots ocupados com canais. Em arquiteturas híbridas, a diferença entre núcleos e threads deve ser interpretada conforme os tipos de núcleo; não assuma SMT em todos eles.

Se usar Linux nativo, registre a saída de `lscpu`, `lscpu -C`, `grep -E 'avx|sse' /proc/cpuinfo | head -1`, `grep . /sys/devices/system/cpu/cpu0/cache/index*/{level,type,size,coherency_line_size,shared_cpu_list}` (repita para CPUs de outros tipos), `sudo dmidecode -t memory`, `lsblk -o NAME,MODEL,SIZE,TRAN,MOUNTPOINTS`, `findmnt -T .`, `lspci -nn | grep -i 'non-volatile\|sata'` e `sudo lspci -s ENDERECO -vv` (substitua ENDERECO pelo identificador do controlador NVMe, exemplo 03:00.0). Use LnkSta para o link negociado e LnkCap para a capacidade. O dmidecode nem sempre informa canais ativos; confirme por controlador/firmware/manual e não chute. Se o dispositivo for SATA, informe que não há link PCIe direto do SSD e use a taxa SATA negociada. Não confunda a L3 de um chiplet com a soma de todas as instâncias.

### Cálculos de hardware

- RAM (GB/s decimal): MT/s × largura agregada em bits / 8 / 1000. Exemplo didático: DDR4-3200 com dois canais de 64 bits = 51,2 GB/s. Substitua pelos dados da sua máquina.
- PCIe Gen3/4/5: 8/16/32 GT/s por lane; GB/s por sentido = GT/s × 128/130 × lanes / 8. Exemplos x4: Gen3 = 3,938; Gen4 = 7,877; Gen5 = 15,754 GB/s. Não são taxas garantidas de SSD; há overhead de protocolo e limites do controlador. Gen1/2: use 2,5/5 GT/s e fator 8/10. SATA 6 Gbit/s, se aplicável: 6 × 8/10 / 8 = 0,6 GB/s.

## 3. Compilar

No Windows, abra PowerShell na pasta dos fontes e teste `g++ --version`. Se não existir, instale [MSYS2](https://www.msys2.org/), abra o terminal **UCRT64** e execute `pacman -Syu` (se pedir para fechar, reabra e repita), depois `pacman -S --needed mingw-w64-ucrt-x86_64-gcc`. No terminal UCRT64, entre na pasta com `cd /c/Arquitetura2`. Alternativamente, no PowerShell use `$env:Path = "C:\msys64\ucrt64\bin;$env:Path"` (ajuste se a instalação estiver em outro lugar).

Windows (PowerShell):

```powershell
cd C:\Arquitetura2
g++ --version
g++ -std=c++17 -O2 -Wall -Wextra experimento_a.cpp -o experimento_a.exe
g++ -std=c++17 -O2 -Wall -Wextra experimento_b.cpp -o experimento_b.exe
```

Linux (GCC com C++17; em Ubuntu/Debian, `sudo apt install build-essential` se necessário):

```bash
g++ --version
g++ -std=c++17 -O2 -Wall -Wextra experimento_a.cpp -o experimento_a
g++ -std=c++17 -O2 -Wall -Wextra experimento_b.cpp -o experimento_b
```

Capture o terminal mostrando versão e comandos como `05_compilacao.png`. No MSYS2 UCRT64, use `./experimento_a.exe` e `./experimento_b.exe` em vez de `.\`.

## 4. Experimento A

Informe a capacidade **total** de L3 em MiB como argumento (ponto para decimais). Exemplo se a máquina tiver 12 MiB; não copie 12 se o valor for outro.

```powershell
.\experimento_a.exe 12 | Tee-Object -FilePath resultado_a.txt
```

Linux: `./experimento_a 12 | tee resultado_a.txt`.

O programa calcula N, arredonda para múltiplo de oito e evita uma potência de dois exata. Usa uma matriz de uint64_t (8 bytes por elemento) em um vetor contíguo, inicializa fora da medição e garante N² × 8 ≥ 2 × L3. Cada percurso soma os mesmos elementos, com verificação da soma. O acesso volatile impede eliminação/reordenação de leituras pelo compilador e impede vetorização dessas leituras; o resultado caracteriza esta implementação escalar. A ordem dos percursos alterna nas três rodadas. Não limpe caches entre percursos; eles são naturalmente afetados pelo conjunto de trabalho. Se a RAM estiver insuficiente, não diminua a matriz abaixo do limite: libere memória ou use outra máquina auditada.

Capture a saída completa em `06_experimento_a.png`. Anote N, tamanho, stride, os seis tempos, médias e slowdown = média colunas / média linhas.

## 5. Experimento B

Execute no disco identificado na etapa 1. O arquivo temporário de 1 GiB (1.073.741.824 bytes, cerca de 1,074 GB) é criado e removido em cada cenário. São seis gravações e seis leituras de 1 GiB ao todo. O buffer de 64 bytes realiza normalmente 16.777.216 operações por direção, e o de 1 MiB, 1.024; chamadas parciais podem elevar o número. A execução pode demorar bastante; não interrompa durante uma rodada. Não use outros programas pesados simultaneamente.

```powershell
.\experimento_b.exe | Tee-Object -FilePath resultado_b.txt
```

Linux: `./experimento_b | tee resultado_b.txt`.

O programa utiliza ReadFile/WriteFile no Windows ou read/write no Linux, sem buffering da biblioteca de streams. O cache de arquivos do SO continua habilitado. Há um flush ao final de cada gravação (FlushFileBuffers/fsync), medido à parte; a taxa de escrita principal inclui esse tempo. A leitura imediatamente posterior pode vir da RAM, mesmo após o flush. Isso não é um benchmark de leitura física a frio. A última parte do arquivo é verificada fora do cronômetro. Os dados são pseudoaleatórios repetidos por bloco; não use sistema de arquivos com compressão ou deduplicação. Se interromper e sobrar `arquivo_teste_arq2.bin`, confira que é o temporário do teste antes de apagá-lo; o programa não sobrescreve arquivos existentes.

Capture o comando e as seis configurações em `07_b_rodadas_1.png`, `08_b_rodadas_2.png` (mais prints se necessário), e o resumo final em `09_b_medias.png`. Não repita o programa só para obter prints: role o terminal ou abra o arquivo de saída e mantenha também as evidências do terminal. A tabela do relatório deve ter tempos de escrita + flush e leitura de cada rodada. Registre as médias de escrita sem flush e do flush separadamente no texto.

Taxa = 1073,741824 MB / tempo médio em segundos. Para comparar com PCIe, divida MB/s por 1000. Se a taxa de leitura ultrapassar o link PCIe, isso é compatível com leitura atendida pelo cache do SO; não significa que o SSD ultrapassou o limite. Compare escrita com flush separadamente. Não alegue contagem de TLB misses ou medição de DMA: são mecanismos explicativos, não contadores coletados.

## 6. Relatório e entrega

Preencha o modelo editável com nome, dados e prints reais. Use imagens recortadas sem esconder os números, e confira que o PDF final tem 3 a 6 páginas legíveis. Se necessário, agrupe prints de um mesmo assunto lado a lado. Mantenha `resultado_a.txt` e `resultado_b.txt` para conferência. As conclusões precisam refletir os números, não apenas a expectativa. A opção (b) é uma hipótese tecnicamente plausível: duplicar L3 pode aproximar sua capacidade do conjunto de trabalho, e Huge Pages podem aumentar o alcance da TLB; não é garantia de ganho, pois a matriz é maior que a L3 original e pode continuar não cabendo integralmente. Não dimensione novamente a matriz para avaliar o upgrade hipotético. O SSD não participa do percurso em RAM quando não há paginação.

Entregue o PDF preenchido e o ZIP com `experimento_a.cpp`, `experimento_b.cpp` e este README. Não entregue o modelo vazio nem o arquivo temporário de 1 GiB. Informe o uso de IA de acordo com a regra do professor.

## Referências técnicas

- Microsoft, [File caching](https://learn.microsoft.com/en-us/windows/win32/fileio/file-caching) e [FlushFileBuffers](https://learn.microsoft.com/pt-br/windows/win32/api/fileapi/nf-fileapi-flushfilebuffers).
- PCI-SIG, [FAQ PCI Express](https://pcisig.com/faq?field_category_value%5B%5D=pci_express_3.0&keys=).
- Linux man-pages: `man 2 read`, `man 2 write`, `man 2 fsync`.
