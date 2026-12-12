#include <iostream>
#include <iomanip>
#include <vector>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <limits>

using namespace std;
using Relogio = chrono::steady_clock;

struct Medicao {
    double tempo;
    uint64_t soma;
};

Medicao medir(const volatile uint64_t* matriz, size_t n, bool porLinhas) {
    uint64_t soma = 0;
    auto inicio = Relogio::now();

    if (porLinhas) {
        for (size_t i = 0; i < n; i++)
            for (size_t j = 0; j < n; j++)
                soma += matriz[i * n + j];
    } else {
        for (size_t j = 0; j < n; j++)
            for (size_t i = 0; i < n; i++)
                soma += matriz[i * n + j];
    }

    return {chrono::duration<double>(Relogio::now() - inicio).count(), soma};
}

int main(int argc, char* argv[]) {
    if (argc != 2) {
        cerr << "Uso: experimento_a <L3_total_em_MiB>\n";
        return 1;
    }
    try {
        size_t pos;
        double l3 = stod(argv[1], &pos);
        if (argv[1][pos] != '\0' || !isfinite(l3) || l3 <= 0 || l3 > 4096)
            throw runtime_error("Informe uma capacidade L3 valida em MiB.");

        // A matriz deve ocupar pelo menos duas vezes a capacidade da L3
        double alvo = 2.0 * l3 * 1024 * 1024;
        size_t n = static_cast<size_t>(ceil(sqrt(alvo / sizeof(uint64_t))));
        n = ((n + 7) / 8) * 8;
        // Evita um stride que seja exatamente uma potencia de dois
        if ((n & (n - 1)) == 0) n += 8;
        if (n > numeric_limits<size_t>::max() / n / sizeof(uint64_t))
            throw runtime_error("Matriz grande demais.");
        size_t elementos = n * n;
        vector<uint64_t> matriz(elementos);
        uint64_t esperado = 0;
        for (size_t i = 0; i < elementos; i++) {
            matriz[i] = i % 97 + 1;
            esperado += matriz[i];
        }

        cout << fixed << setprecision(3)
             << "EXPERIMENTO A - Localidade espacial\n"
             << "L3 informada: " << l3 << " MiB\n"
             << "Matriz: " << n << " x " << n << " (uint64_t, 8 bytes)\n"
             << "Tamanho: " << elementos * sizeof(uint64_t) << " bytes / "
             << elementos * sizeof(uint64_t) / 1048576.0 << " MiB\n"
             << "Salto por colunas: " << n * sizeof(uint64_t) << " bytes\n"
             << "Soma esperada: " << esperado << "\n\n";

        double totalLinhas = 0, totalColunas = 0;
        // volatile impede que o compilador elimine ou reordene os acessos medidos
        for (int rodada = 1; rodada <= 3; rodada++) {
            Medicao linhas, colunas;
            // Alterna a ordem para reduzir a vantagem de executar sempre primeiro
            if (rodada % 2 == 1) {
                linhas = medir(matriz.data(), n, true);
                colunas = medir(matriz.data(), n, false);
            } else {
                colunas = medir(matriz.data(), n, false);
                linhas = medir(matriz.data(), n, true);
            }
            if (linhas.soma != esperado || colunas.soma != esperado)
                throw runtime_error("As somas nao conferem.");
            totalLinhas += linhas.tempo;
            totalColunas += colunas.tempo;
            cout << setprecision(6) << "Rodada " << rodada
                 << " | linhas: " << linhas.tempo << " s | colunas: "
                 << colunas.tempo << " s | somas OK\n";
        }
        cout << "\nMedia linhas: " << totalLinhas / 3 << " s\n"
             << "Media colunas: " << totalColunas / 3 << " s\n"
             << setprecision(3) << "Slowdown: " << totalColunas / totalLinhas << " x\n";
    } catch (const exception& e) {
        cerr << "Erro: " << e.what() << '\n';
        return 1;
    }
}
