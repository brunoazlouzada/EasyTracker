# EasyTracker

Aplicativo local de gerenciamento de refeições desenvolvido em C++.

O EasyTracker permite registrar refeições, calcular valores nutricionais aproximados, acompanhar metas diárias e visualizar resumos de consumo alimentar por período.

## Funcionalidades

* Cadastro e login de usuários
* Registro de refeições com cálculo automático de nutrientes
* Sugestão de refeição com Gemini
* Resumo diário, semanal, mensal e personalizado
* Metas diárias com barras de progresso
* Sugestão automática de metas com base no perfil do usuário
* Histórico de refeições por data
* Edição e remoção de refeições
* Exportação CSV dos registros
* Banco de dados local SQLite
* Segurança com hash de senha, sessão por cookie e proteção CSRF

## Organização do projeto

* `src/main.cpp`: ponto de entrada do sistema.
* `src/app.hpp`: aplicação principal, rotas, servidor, banco e serviços.
* `src/models.hpp`: modelos de dados usados pelo sistema.
* `src/README_ESTRUTURA.md`: explicação da estrutura do código.
* `templates/estilos.html`: estilos e aparência da interface.
* `templates/register.html`: tela de cadastro.
* `static/`: logo, ícones e manifesto do aplicativo.

## Dependências

Para compilar o projeto no Linux, instale:

```bash
sudo apt update
sudo apt install -y build-essential libsqlite3-dev libcurl4-openssl-dev libssl-dev
```

## Configuração do Gemini

Copie o arquivo de exemplo:

```bash
cp .env.example .env
```

Depois edite o arquivo `.env`:

```env
GOOGLE_API_KEY=sua_chave_gemini_aqui
GEMINI_MODEL=gemini-2.5-flash
```

O arquivo `.env` não deve ser enviado para o GitHub, pois pode conter chaves privadas.

## Compilar e executar

Compile o projeto com:

```bash
make
```

Execute o aplicativo:

```bash
./easytracker
```

Depois abra no navegador:

```text
http://127.0.0.1:5000
```

## Observação

Os valores nutricionais calculados pelo EasyTracker são estimativas aproximadas e servem apenas para acompanhamento pessoal.
