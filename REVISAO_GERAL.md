# Revisão geral do EasyTracker

Esta versão foi revisada arquivo por arquivo, com foco em bugs, segurança, limpeza e manutenção.

## Correções principais

- Corrigido placeholder `[[SEXO]]` no cadastro, que antes podia aparecer literalmente no HTML.
- Adicionada validação no servidor para sexo, objetivo, peso, altura e idade no cadastro.
- Corrigido redirecionamento ao editar/remover refeição dentro dos resumos.
- Removido campo `redirect` duplicado em formulários de remoção.
- Corrigido `confirm()` do botão remover na lista diária.
- Exportação CSV agora preserva corretamente o tipo do resumo atual.
- Validação de data ficou mais rigorosa, evitando datas inválidas como `2026-99-99`.
- Redirecionamentos locais agora passam por validação para evitar destinos inválidos ou inseguros.
- Resposta HTTP para erros do Gemini agora usa status adequado, como `503 Service Unavailable` ou `502 Bad Gateway`.
- Ajustada a integração Gemini para retornar erro JSON amigável quando a chamada falha.
- Melhorada a prioridade da base de alimentos: agora termos mais específicos ganham de termos genéricos, por exemplo `arroz integral` não cai mais em `arroz branco`.
- Corrigidos usos de data/hora para evitar chamadas não seguras em ambiente com threads.
- Removidas funções antigas e não usadas de sugestão.
- Removido `APP_SECRET` do `.env.example`, pois não era usado pelo código.
- Removidos estilos antigos de cálculo manual que não eram mais utilizados.
- Ajustado `CMakeLists.txt` para compilar corretamente com libcurl via `pkg-config`.

## Testes executados

- Compilação com `make`.
- Compilação com `cmake`.
- Teste local de cadastro.
- Teste local de registro de refeição.
- Teste local de visualização do resumo diário.
- Teste local de remoção de refeição dentro do resumo.
- Teste local da rota Gemini sem chave configurada, retornando erro JSON adequado.

## Observação

O cálculo nutricional continua sendo aproximado. A sugestão com Gemini depende da chave `GOOGLE_API_KEY` no arquivo `.env`.
