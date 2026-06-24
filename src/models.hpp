#pragma once

#include <optional>
#include <string>
#include <vector>

struct Macros {
    double proteinas = 0.0;
    double carboidratos = 0.0;
    double gorduras = 0.0;
    double calorias = 0.0;
};

struct Usuario {
    int id = 0;
    std::string email;
    std::string nome;
    std::string senha_hash;
    std::string sexo;
    std::optional<double> peso;
    std::optional<int> altura;
    std::optional<int> idade;
    std::string objetivo;
    std::optional<double> tmb;
};

struct Refeicao {
    int id = 0;
    std::string texto;
    double proteinas = 0.0;
    double carboidratos = 0.0;
    double gorduras = 0.0;
    double calorias = 0.0;
    std::string horario;
};

struct SugestaoRefeicao {
    std::string nome;
    std::vector<std::string> ingredientes;
    std::vector<std::string> quantidades;
    Macros macros;
};

struct MetasDiarias {
    double proteinas = 150.0;
    double carboidratos = 300.0;
    double gorduras = 70.0;
    double calorias = 2500.0;
};

struct RefeicaoExport {
    std::string data;
    Refeicao refeicao;
};

struct PeriodoResumo {
    std::string tipo;
    std::string titulo;
    std::string inicio;
    std::string fim;
};

struct PeriodStats {
    int refeicoes = 0;
    int dias = 1;
    double media_calorias_dia = 0.0;
    std::string maior_data;
    double maior_calorias = 0.0;
    std::string menor_data;
    double menor_calorias = 0.0;
};
