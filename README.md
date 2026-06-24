# EasyTracker

Aplicativo local de gerenciamento de refeições desenvolvido em C++.

## Funcionalidades

- Cadastro e login
- Registro de refeições com cálculo automático
- Sugestão de refeição com Gemini na tela de adicionar refeição
- Aviso quando algum alimento não é reconhecido pelo cálculo local
- Resumo diário, semanal, mensal e personalizado
- Aba ativa destacada nos resumos
- Estatísticas de período: refeições, média diária, maior e menor consumo
- Metas diárias com barras de progresso
- Sugestão automática de metas baseada no perfil
- Histórico por data
- Edição e remoção de refeições
- Exportação CSV com total final do período
- Banco local SQLite
- Segurança básica com hash de senha, sessão por cookie e CSRF

## Organização

- `src/main.cpp`: ponto de entrada.
- `src/app.hpp`: aplicação, rotas, banco, servidor e serviços.
- `src/models.hpp`: modelos de dados.
- `src/README_ESTRUTURA.md`: explicação da estrutura.
- `templates/estilos.html`: aparência.
- `static/`: ícones e manifesto.

## Dependências

```bash
sudo apt update
sudo apt install -y build-essential libsqlite3-dev libcurl4-openssl-dev libssl-dev
```

## Gemini

Copie o arquivo de exemplo:

```bash
cp .env.example .env
```

Edite o `.env`:

```env
GOOGLE_API_KEY=sua_chave_gemini_aqui
GEMINI_MODEL=gemini-2.5-flash
```

Nunca envie o arquivo `.env` para GitHub.

## Compilar e executar

```bash
make
./easytracker
```

Depois abra:

```text
http://127.0.0.1:5000
```

Os valores nutricionais são estimativas aproximadas e servem apenas para acompanhamento pessoal.


## Base de alimentos ampliada

A base nutricional foi ampliada com mais nomes comuns no Brasil, sinônimos e medidas caseiras, incluindo carnes, aves, peixes, frutas, verduras, legumes, massas, pães, pratos prontos, laticínios, suplementos e itens regionais.

O cálculo continua sendo uma estimativa aproximada.


## Remoção dentro dos resumos

A lista de refeições dos resumos diário, semanal, mensal e personalizado possui botões de edição e remoção. Ao remover ou editar, o app volta para o mesmo resumo em que o usuário estava.

## Revisão geral

Esta versão passou por revisão geral de código. Foram corrigidos problemas de cadastro, redirecionamento, remoção/edição de refeições, exportação do CSV, validação de datas, resposta do Gemini e limpeza de código/CSS não utilizado.


## Metas padrão no cadastro

Ao criar uma conta, o EasyTracker calcula automaticamente uma sugestão inicial de metas com base nos dados do perfil e no objetivo escolhido. Essas metas são salvas como padrão do usuário e uma mensagem é exibida na tela inicial avisando que a configuração foi aplicada.
