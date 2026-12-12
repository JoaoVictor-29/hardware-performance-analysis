#include <iostream>
#include <iomanip>
#include <vector>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <array>
#include <algorithm>
#include <cerrno>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

using namespace std;
using Relogio = chrono::steady_clock;
const uint64_t TAMANHO = 1024ULL * 1024 * 1024; // 1 GiB
const char* NOME = "arquivo_teste_arq2.bin";

// Usa a API do sistema, sem o buffer adicional de fstream ou stdio
class Arquivo {
#ifdef _WIN32
    HANDLE fd;
#else
    int fd;
#endif
public:
    Arquivo() {
#ifdef _WIN32
        fd = CreateFileA(NOME, GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                         CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (fd == INVALID_HANDLE_VALUE)
#else
        fd = open(NOME, O_CREAT | O_EXCL | O_RDWR, 0600);
        if (fd == -1)
#endif
            throw runtime_error("Nao foi possivel criar o arquivo de teste (verifique se ja existe).");
    }
    Arquivo(const Arquivo&) = delete;
    Arquivo& operator=(const Arquivo&) = delete;
    ~Arquivo() {
#ifdef _WIN32
        CloseHandle(fd);
        DeleteFileA(NOME);
#else
        close(fd);
        unlink(NOME);
#endif
    }
    size_t transferir(unsigned char* buffer, size_t tamanho, bool gravar) {
#ifdef _WIN32
        DWORD feitos = 0;
        BOOL ok = gravar ? WriteFile(fd, buffer, static_cast<DWORD>(tamanho), &feitos, nullptr)
                         : ReadFile(fd, buffer, static_cast<DWORD>(tamanho), &feitos, nullptr);
        if (!ok) throw runtime_error("Falha na operacao de E/S.");
#else
        ssize_t feitos;
        do {
            feitos = gravar ? write(fd, buffer, tamanho) : read(fd, buffer, tamanho);
        } while (feitos < 0 && errno == EINTR);
        if (feitos < 0) throw runtime_error("Falha na operacao de E/S.");
#endif
        if (feitos == 0) throw runtime_error("Transferencia incompleta.");
        return static_cast<size_t>(feitos);
    }
    void sincronizar() {
#ifdef _WIN32
        if (!FlushFileBuffers(fd))
#else
        if (fsync(fd) != 0)
#endif
            throw runtime_error("Falha ao sincronizar o arquivo.");
    }
    void voltarInicio() {
#ifdef _WIN32
        LARGE_INTEGER zero{};
        if (!SetFilePointerEx(fd, zero, nullptr, FILE_BEGIN))
#else
        if (lseek(fd, 0, SEEK_SET) == -1)
#endif
            throw runtime_error("Falha ao voltar ao inicio.");
    }
};

struct Medicao {
    double escrita, flush, leitura;
    uint64_t chamadasEscrita, chamadasLeitura;
};

double segundos(Relogio::time_point inicio) {
    return chrono::duration<double>(Relogio::now() - inicio).count();
}

double taxa(double tempo) {
    return TAMANHO / 1000000.0 / tempo; // MB/s decimal
}

Medicao testar(size_t tamanhoBuffer) {
    vector<unsigned char> buffer(tamanhoBuffer);
    // Dados pseudoaleatorios, com o mesmo prefixo para ambos os buffers
    uint32_t estado = 123456789;
    for (auto& byte : buffer) {
        estado ^= estado << 13;
        estado ^= estado >> 17;
        estado ^= estado << 5;
        byte = static_cast<unsigned char>(estado);
    }
    auto original = buffer;
    Arquivo arquivo;
    Medicao m{};

    auto transferirTudo = [&](bool gravar, uint64_t& chamadas) {
        uint64_t total = 0;
        while (total < TAMANHO) {
            size_t bloco = static_cast<size_t>(min<uint64_t>(tamanhoBuffer, TAMANHO - total));
            size_t feitos = 0;
            while (feitos < bloco) {
                feitos += arquivo.transferir(buffer.data() + feitos, bloco - feitos, gravar);
                chamadas++;
            }
            total += feitos;
        }
    };

    auto inicio = Relogio::now();
    transferirTudo(true, m.chamadasEscrita);
    m.escrita = segundos(inicio);
    inicio = Relogio::now();
    arquivo.sincronizar();
    m.flush = segundos(inicio);
    arquivo.voltarInicio();
    // A leitura e feita logo apos a escrita: o cache do SO continua ativo
    inicio = Relogio::now();
    transferirTudo(false, m.chamadasLeitura);
    m.leitura = segundos(inicio);
    if (buffer != original) throw runtime_error("Ultimo bloco lido difere do gravado.");
    return m;
}

int main() {
    try {
        if (filesystem::space(filesystem::current_path()).available < TAMANHO + 256ULL * 1024 * 1024)
            throw runtime_error("Espaco livre insuficiente.");
        cout << "EXPERIMENTO B - E/S sequencial\n"
             << "Pasta: " << filesystem::current_path().string() << '\n'
             << "Arquivo: " << TAMANHO << " bytes (1 GiB)\n"
             << "Cache do SO ativo; flush uma vez ao final da escrita.\n"
             << fixed << setprecision(6) << flush;
        array<size_t, 2> buffers{64, 1048576};
        array<Medicao, 2> totais{};
        for (int rodada = 1; rodada <= 3; rodada++) {
            for (int k = 0; k < 2; k++) {
                int i = rodada % 2 ? k : 1 - k;
                cout << "\nRodada " << rodada << " | buffer " << buffers[i] << " bytes\n" << flush;
                Medicao m = testar(buffers[i]);
                totais[i].escrita += m.escrita;
                totais[i].flush += m.flush;
                totais[i].leitura += m.leitura;
                cout << "Escrita: " << m.escrita << " s | flush: " << m.flush << " s\n"
                     << "Escrita + flush: " << m.escrita + m.flush << " s\n"
                     << "Leitura: " << m.leitura << " s\n"
                     << "Chamadas E/L: " << m.chamadasEscrita << " / " << m.chamadasLeitura << '\n'
                     << "Taxa E: " << taxa(m.escrita + m.flush) << " MB/s | L: "
                     << taxa(m.leitura) << " MB/s\n" << flush;
            }
        }
        cout << "\nMEDIAS DAS 3 RODADAS\n";
        for (int i = 0; i < 2; i++) {
            double e = totais[i].escrita / 3, f = totais[i].flush / 3, l = totais[i].leitura / 3;
            cout << "Buffer " << buffers[i] << " bytes\n"
                 << "Escrita: " << e << " s | flush: " << f << " s\n"
                 << "Escrita + flush: " << e + f << " s | leitura: " << l << " s\n"
                 << "Taxa E sem flush: " << taxa(e) << " MB/s\n"
                 << "Taxa E com flush: " << taxa(e + f) << " MB/s | L: " << taxa(l) << " MB/s\n";
        }
    } catch (const exception& e) {
        cerr << "Erro: " << e.what() << '\n';
        return 1;
    }
}
