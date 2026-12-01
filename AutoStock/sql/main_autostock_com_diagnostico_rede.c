#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <libpq-fe.h>
#include <limits.h>

#define TAM 128
#define MAX_PRECO 99999999.99

void lerStr(const char *msg, char *dest, size_t tam) {
    printf("%s", msg);
    if (fgets(dest, tam, stdin) == NULL) {
        printf("\nentrada encerrada.\n");
        exit(0);
    }
    dest[strcspn(dest, "\n")] = '\0';
}

int lerNum(const char *msg, int *valor) {
    char texto[TAM], *fim;
    lerStr(msg, texto, sizeof(texto));
    errno = 0;
    long n = strtol(texto, &fim, 10);
    while (isspace((unsigned char)*fim)) fim++;
    if (texto[0] == '\0' || *fim != '\0' || errno == ERANGE
        || n < 0 || n > INT_MAX) {
        printf("digite um numero inteiro valido.\n");
        return 0;
    }
    *valor = (int)n;
    return 1;
}

int lerPreco(char *preco, size_t tam) {
    char texto[TAM], *fim;
    lerStr("preco (ex.: 35.90): ", texto, sizeof(texto));
    errno = 0;
    double v = strtod(texto, &fim);
    while (isspace((unsigned char)*fim)) fim++;
    if (texto[0] == '\0' || *fim != '\0' || errno == ERANGE
        || v < 0 || v > MAX_PRECO) {
        printf("digite um preco valido e nao negativo.\n");
        return 0;
    }
    snprintf(preco, tam, "%.2f", v);
    return 1;
}
/* ---------- conexao com o banco de dados ---------- */

PGconn *conectar(void) {
    const char *host = getenv("AUTOSTOCK_DB_HOST");
    const char *senha = getenv("AUTOSTOCK_DB_PASSWORD");

    /* Se nenhum endereco for informado, utiliza a propria maquina. */
    if (host == NULL || host[0] == '\0') {
        host = "localhost";
    }

    const char *keywords[] = {
        "host",
        "port",
        "dbname",
        "user",
        "password",
        "connect_timeout",
        "application_name",
        NULL
    };

    const char *values[] = {
        host,
        "5432",
        "autock001",
        "admin",
        senha,
        "5",
        "AutoStock",
        NULL
    };

    PGconn *c = PQconnectdbParams(keywords, values, 0);

    if (PQstatus(c) != CONNECTION_OK) {
        printf("Falha na conexao: %s\n", PQerrorMessage(c));
        PQfinish(c);
        return NULL;
    }

    printf("Conexao com o PostgreSQL realizada!\n");
    return c;
}

/* ---------- diagnostico de conectividade de rede ---------- */
void diagnosticoRede(PGconn *c) {
    printf("\n========== DIAGNOSTICO DE REDE ==========\n");

    printf("Servidor configurado: %s\n",
           PQhost(c) != NULL ? PQhost(c) : "nao informado");

    printf("Porta configurada: %s\n",
           PQport(c) != NULL ? PQport(c) : "nao informada");

    printf("Banco de dados: %s\n",
           PQdb(c) != NULL ? PQdb(c) : "nao informado");

    if (PQstatus(c) != CONNECTION_OK) {
        printf("Estado: CONEXAO INDISPONIVEL\n");
        printf("Detalhes: %s\n", PQerrorMessage(c));
        printf("========================================\n");
        return;
    }

    PGresult *r = PQexec(c, "SELECT 1");

    if (r == NULL) {
        printf("Estado: FALHA NO TESTE DE COMUNICACAO\n");
        printf("Detalhes: %s\n", PQerrorMessage(c));
        printf("========================================\n");
        return;
    }

    if (PQresultStatus(r) == PGRES_TUPLES_OK) {
        printf("Estado: SERVIDOR ACESSIVEL\n");
        printf("Teste de comunicacao: SUCESSO\n");
        printf("Resposta do servidor: %s\n",
               PQgetvalue(r, 0, 0));
    } else {
        printf("Estado: FALHA NO TESTE DE COMUNICACAO\n");
        printf("Detalhes: %s\n", PQresultErrorMessage(r));
    }

    PQclear(r);

    printf("========================================\n");
}


/* ---------- log: grava quem fez o que ---------- */
void logar(PGconn *c, int usuarioId, const char *acao, const char *detalhe) {
    char id[12];
    const char *v[3];

    /* Usuario desconhecido recebe NULL no banco. */
    if (usuarioId > 0) {
        snprintf(id, sizeof(id), "%d", usuarioId);
        v[0] = id;
    } else {
        v[0] = NULL;
    }

    v[1] = acao;
    v[2] = detalhe;

    PGresult *r = PQexecParams(c,
        "INSERT INTO log_acoes (usuario_id, acao, detalhe) "
        "VALUES ($1::int, $2, $3)",
        3, NULL, v, NULL, NULL, 0);

    if (r == NULL || PQresultStatus(r) != PGRES_COMMAND_OK) {
        printf("Erro ao registrar log: %s\n",
               r != NULL ? PQresultErrorMessage(r) : PQerrorMessage(c));
    }

    if (r != NULL) {
        PQclear(r);
    }
}


/* ---------- login: hash da senha comparado no banco, 3 tentativas ---------- */
int login(PGconn *c, int *usuarioId, char *perfil, int *trocarSenha) {
    char l[31], s[65];
    for (int t = 1; t <= 3; t++) {
        lerStr("\nlogin: ", l, sizeof(l));
        lerStr("senha: ", s, sizeof(s));
        const char *v[2] = {l, s};
        PGresult *r = PQexecParams(c,
            "SELECT id, perfil, trocar_senha FROM usuarios "
            "WHERE login=$1 AND senha_hash=encode(digest($2,'sha256'),'hex') "
            "AND ativo=TRUE",
            2, NULL, v, NULL, NULL, 0);
        if (PQresultStatus(r) == PGRES_TUPLES_OK && PQntuples(r) == 1) {
            *usuarioId = atoi(PQgetvalue(r, 0, 0));
            snprintf(perfil, 21, "%s", PQgetvalue(r, 0, 1));
            *trocarSenha = (strcmp(PQgetvalue(r, 0, 2), "t") == 0);
            PQclear(r);
            return 1;
        }
        PQclear(r);
        printf("login ou senha invalidos (%d de 3).\n", t);
    }
    logar(c, 0, "LOGIN FALHOU", "3 tentativas invalidas");
    printf("acesso bloqueado.\n");
    return 0;
}

/* ---------- troca de senha obrigatoria no primeiro acesso ---------- */
void trocarSenha(PGconn *c, int usuarioId) {
    char nova[65], confirma[65];
    printf("\n*** primeiro acesso: troque a senha ***\n");
    while (1) {
        lerStr("nova senha (min. 6): ", nova, sizeof(nova));
        if (strlen(nova) < 6) { printf("senha muito curta.\n"); continue; }
        lerStr("confirme: ", confirma, sizeof(confirma));
        if (strcmp(nova, confirma) != 0) { printf("nao conferem.\n"); continue; }
        break;
    }
    char id[12];
    const char *v[2] = {nova};
    snprintf(id, sizeof(id), "%d", usuarioId);
    v[1] = id;
    PGresult *r = PQexecParams(c,
        "UPDATE usuarios SET senha_hash=encode(digest($1,'sha256'),'hex'), "
        "trocar_senha=FALSE WHERE id=$2::int",
        2, NULL, v, NULL, NULL, 0);
    if (PQresultStatus(r) == PGRES_COMMAND_OK)
        logar(c, usuarioId, "TROCOU SENHA", "");
    PQclear(r);
}

/* ---------- pecas ---------- */
void listPecas(PGconn *c) {
    /* COALESCE troca NULL por um texto: pecas cadastradas antes da coluna
       distribuidora existir ficam com NULL nela. */
    PGresult *r = PQexec(c,
        "SELECT id, codigo, nome, COALESCE(distribuidora,'nao informada'), "
        "quantidade, preco FROM pecas ORDER BY id");
    if (PQresultStatus(r) != PGRES_TUPLES_OK) {
        printf("erro: %s\n", PQerrorMessage(c));
        PQclear(r); return;
    }
    if (PQntuples(r) == 0) printf("\nnenhuma peca cadastrada.\n");
    else printf("\n== PECAS EM ESTOQUE ==\n");
    for (int i = 0; i < PQntuples(r); i++)
        printf("ID:%s | Cod:%s | %s | Distribuidora:%s | Qtd:%s | R$ %s\n",
               PQgetvalue(r,i,0), PQgetvalue(r,i,1), PQgetvalue(r,i,2),
               PQgetvalue(r,i,3), PQgetvalue(r,i,4), PQgetvalue(r,i,5));
    PQclear(r);
}

void cadPeca(PGconn *c, int usuarioId) {
    char codigo[21], nome[101], dist[101], qtd[TAM], preco[40];
    int q;
    lerStr("codigo da peca: ", codigo, sizeof(codigo));
    lerStr("nome da peca: ", nome, sizeof(nome));
    lerStr("distribuidora: ", dist, sizeof(dist));
    if (codigo[0]=='\0' || nome[0]=='\0' || dist[0]=='\0') {
        printf("campos vazios.\n"); return;
    }
    if (!lerNum("quantidade: ", &q)) return;
    snprintf(qtd, sizeof(qtd), "%d", q);
    if (!lerPreco(preco, sizeof(preco))) return;

    /* 5 valores no vetor = 5 parametros ($1..$5) no SQL = 5 no argumento nParams */
    const char *v[5] = {codigo, nome, qtd, preco, dist};
    PGresult *r = PQexecParams(c,
        "INSERT INTO pecas (codigo,nome,quantidade,preco,distribuidora) "
        "VALUES ($1,$2,$3::int,$4::numeric,$5)",
        5, NULL, v, NULL, NULL, 0);
    if (PQresultStatus(r) == PGRES_COMMAND_OK) {
        char d[255];
        snprintf(d, sizeof(d), "cadastrou peca %s (%s), distribuidora %s",
                 codigo, nome, dist);
        logar(c, usuarioId, "CADASTROU PECA", d);
        printf("\npeca cadastrada com sucesso!\n");
    } else {
        printf("\nerro: %s\n", PQresultErrorMessage(r));
    }
    PQclear(r);
}

/* entrada (delta=1) ou baixa (delta=-1); o SQL impede estoque negativo */
void movimentar(PGconn *c, int usuarioId, int delta, const char *tipo) {
    int idNum, qtd;
    char id[TAM], dlt[16];
    if (!lerNum("id da peca: ", &idNum)) return;   /* id agora e validado como numero */
    if (!lerNum("quantidade: ", &qtd) || qtd <= 0) {
        printf("a quantidade deve ser maior que zero.\n");
        return;
    }
    snprintf(id, sizeof(id), "%d", idNum);
    snprintf(dlt, sizeof(dlt), "%d", delta * qtd);
    const char *v[2] = {dlt, id};

    /* RETURNING devolve os dados da linha alterada, entao ja temos nome e
       distribuidora para a mensagem sem fazer um SELECT separado.
       Atencao: com RETURNING o resultado vem como PGRES_TUPLES_OK (e nao
       PGRES_COMMAND_OK), e o numero de linhas alteradas e PQntuples(). */
    PGresult *r = PQexecParams(c,
        "UPDATE pecas SET quantidade=quantidade+$1::int "
        "WHERE id=$2::int AND quantidade+$1::int>=0 "
        "RETURNING id, nome, COALESCE(distribuidora,'nao informada'), quantidade",
        2, NULL, v, NULL, NULL, 0);

    if (PQresultStatus(r) != PGRES_TUPLES_OK) {
        /* erro de verdade (permissao, coluna inexistente...): mostra a causa */
        printf("erro SQL: %s\n", PQresultErrorMessage(r));
    } else if (PQntuples(r) == 0) {
        /* o comando rodou, mas nenhuma linha bateu no WHERE */
        printf("falha: peca inexistente");
        if (delta < 0) printf(" ou estoque insuficiente");
        printf(".\n");
    } else {
        char d[255];
        snprintf(d, sizeof(d),
                 "%s de %d un. da peca id %s, %s, distribuidora %s (estoque atual: %s)",
                 tipo, qtd, PQgetvalue(r,0,0), PQgetvalue(r,0,1),
                 PQgetvalue(r,0,2), PQgetvalue(r,0,3));
        logar(c, usuarioId, tipo, d);
        printf("\n%s\n", d);   /* o mesmo aviso vai para o log e para a tela */
    }
    PQclear(r);
}

/* ---------- somente gerente ---------- */
void alterarPreco(PGconn *c, int usuarioId) {
    int idNum;
    char id[TAM], novo[40], antigo[40];
    if (!lerNum("id da peca: ", &idNum)) return;
    snprintf(id, sizeof(id), "%d", idNum);
    if (!lerPreco(novo, sizeof(novo))) return;

    /* le o preco atual antes de mudar, para o log mostrar "de X para Y" */
    const char *q[1] = {id};
    PGresult *a = PQexecParams(c,
        "SELECT preco FROM pecas WHERE id=$1::int",
        1, NULL, q, NULL, NULL, 0);
    if (PQresultStatus(a) != PGRES_TUPLES_OK || PQntuples(a) != 1) {
        printf("peca inexistente.\n");
        PQclear(a);
        return;
    }
    snprintf(antigo, sizeof(antigo), "%s", PQgetvalue(a, 0, 0));
    PQclear(a);

    const char *v[2] = {novo, id};
    PGresult *r = PQexecParams(c,
        "UPDATE pecas SET preco=$1::numeric WHERE id=$2::int",
        2, NULL, v, NULL, NULL, 0);
    if (PQresultStatus(r) == PGRES_COMMAND_OK) {
        char d[255];
        snprintf(d, sizeof(d), "preco da peca id %s: R$ %s -> R$ %s",
                 id, antigo, novo);
        logar(c, usuarioId, "ALTEROU PRECO", d);
        printf("\n%s\n", d);
    } else {
        printf("erro: %s\n", PQresultErrorMessage(r));
    }
    PQclear(r);
}

/* ---------- somente admin: gestao de usuarios ---------- */

void listarUsuarios(PGconn *c) {
    PGresult *r = PQexec(c,
        "SELECT id, login, COALESCE(nome_completo,''), perfil, ativo "
        "FROM usuarios ORDER BY id");
    if (PQresultStatus(r) != PGRES_TUPLES_OK) {
        printf("erro: %s\n", PQerrorMessage(c));
        PQclear(r);
        return;
    }
    printf("\n== USUARIOS ==\n");
    for (int i = 0; i < PQntuples(r); i++)
        printf("ID:%s | %s | %s | %s | %s\n",
               PQgetvalue(r,i,0), PQgetvalue(r,i,1), PQgetvalue(r,i,2),
               PQgetvalue(r,i,3),
               /* o libpq devolve boolean como texto: "t" ou "f" */
               strcmp(PQgetvalue(r,i,4), "t") == 0 ? "ativo" : "INATIVO");
    PQclear(r);
}

void criarUsuario(PGconn *c, int adminId) {
    char login[31], nome[101], senha[65], perfil[21];
    int op;

    lerStr("login (max. 30): ", login, sizeof(login));
    lerStr("nome completo: ", nome, sizeof(nome));
    if (login[0] == '\0' || nome[0] == '\0') {
        printf("campos vazios.\n");
        return;
    }

    /* o perfil vem de um menu fechado: nao deixa digitar texto livre,
       senao um erro de digitacao cria um usuario sem menu associado */
    printf("perfil: 1 - estoquista | 2 - gerente | 3 - admin\n");
    if (!lerNum("opcao: ", &op)) return;
    if      (op == 1) snprintf(perfil, sizeof(perfil), "estoquista");
    else if (op == 2) snprintf(perfil, sizeof(perfil), "gerente");
    else if (op == 3) snprintf(perfil, sizeof(perfil), "admin");
    else { printf("perfil invalido.\n"); return; }

    lerStr("senha temporaria (min. 6): ", senha, sizeof(senha));
    if (strlen(senha) < 6) {
        printf("senha muito curta.\n");
        return;
    }

    const char *v[4] = {login, nome, senha, perfil};
    /* trocar_senha=TRUE: o proprio usuario define a senha dele no 1o acesso,
       entao o admin nao precisa saber a senha final de ninguem */
    PGresult *r = PQexecParams(c,
        "INSERT INTO usuarios (login, nome_completo, senha_hash, perfil, ativo, trocar_senha) "
        "VALUES ($1, $2, encode(digest($3,'sha256'),'hex'), $4, TRUE, TRUE)",
        4, NULL, v, NULL, NULL, 0);

    if (PQresultStatus(r) == PGRES_COMMAND_OK) {
        char d[255];
        snprintf(d, sizeof(d), "criou usuario %s (perfil %s)", login, perfil);
        logar(c, adminId, "CRIOU USUARIO", d);
        printf("\n%s\n", d);
    } else {
        /* 23505 = unique_violation: o login ja existe. Checar o codigo e mais
           robusto que procurar texto na mensagem de erro (que muda com o idioma) */
        const char *st = PQresultErrorField(r, PG_DIAG_SQLSTATE);
        if (st != NULL && strcmp(st, "23505") == 0)
            printf("esse login ja existe.\n");
        else
            printf("erro: %s\n", PQresultErrorMessage(r));
    }
    PQclear(r);
}

/* ativar=0 desativa, ativar=1 reativa. Nada e apagado: o historico do log fica. */
void mudarStatusUsuario(PGconn *c, int adminId, int ativar) {
    int idNum;
    char id[TAM];

    if (!lerNum("id do usuario: ", &idNum)) return;

    /* sem isso o admin se tranca para fora; e, como so admin chega aqui,
       garante que sempre sobra pelo menos um admin ativo */
    if (!ativar && idNum == adminId) {
        printf("voce nao pode desativar a propria conta.\n");
        return;
    }

    snprintf(id, sizeof(id), "%d", idNum);
    const char *v[2] = {ativar ? "true" : "false", id};

    /* IS DISTINCT FROM (e nao <>) porque a coluna ativo aceita NULL, e
       NULL <> TRUE da NULL, ou seja, a linha nunca seria atualizada */
    PGresult *r = PQexecParams(c,
        "UPDATE usuarios SET ativo=$1::boolean "
        "WHERE id=$2::int AND ativo IS DISTINCT FROM $1::boolean "
        "RETURNING login",
        2, NULL, v, NULL, NULL, 0);

    if (PQresultStatus(r) != PGRES_TUPLES_OK) {
        printf("erro: %s\n", PQresultErrorMessage(r));
    } else if (PQntuples(r) == 0) {
        printf("usuario inexistente ou ja estava nesse estado.\n");
    } else {
        char d[255];
        snprintf(d, sizeof(d), "%s usuario id %s (%s)",
                 ativar ? "reativou" : "desativou", id, PQgetvalue(r,0,0));
        logar(c, adminId, ativar ? "REATIVOU USUARIO" : "DESATIVOU USUARIO", d);
        printf("\n%s\n", d);
    }
    PQclear(r);
}

void verLog(PGconn *c) {
    /* LEFT JOIN mantem as linhas com usuario_id 0 (login falho), que nao
       existe na tabela usuarios; COALESCE mostra um texto no lugar do NULL.
       O log guarda o login de quem agiu, nunca a senha. */
    PGresult *r = PQexec(c,
        "SELECT to_char(l.data_hora,'DD/MM/YYYY HH24:MI:SS'), "
        "COALESCE(u.login,'(desconhecido)'), l.acao, COALESCE(l.detalhe,'') "
        "FROM log_acoes l LEFT JOIN usuarios u ON u.id = l.usuario_id "
        "ORDER BY l.data_hora DESC, l.id DESC LIMIT 50");
    if (PQresultStatus(r) != PGRES_TUPLES_OK) {
        printf("erro: %s\n", PQerrorMessage(c));
        PQclear(r);
        return;
    }
    printf("\n== LOG (ultimas 50 acoes) ==\n");
    for (int i = 0; i < PQntuples(r); i++)
        printf("%s | %s | %s | %s\n",
               PQgetvalue(r,i,0), PQgetvalue(r,i,1),
               PQgetvalue(r,i,2), PQgetvalue(r,i,3));
    PQclear(r);
}

/* ---------- menus ---------- */
void menuEstoquista(PGconn *c, int usuarioId) {
    int op = -1;   /* inicializado: se lerNum falhar na 1a vez, op nao fica com lixo */
    do {
        printf("\n== AUTOSTOCK - ESTOQUISTA ==\n");
        printf("1 - cadastrar peca\n2 - entrada de pecas\n3 - baixa de pecas\n");
        printf("4 - listar\n5 - diagnostico de rede\n0 - sair\n");
        /* entrada invalida: op volta para -1 para o menu nao fechar por engano */
        if (!lerNum("opcao: ", &op)) { op = -1; continue; }
        if (op==1) cadPeca(c, usuarioId);
        else if (op==2) movimentar(c, usuarioId, +1, "ENTRADA");
        else if (op==3) movimentar(c, usuarioId, -1, "BAIXA");
        else if (op==4) listPecas(c);
        else if (op==5) diagnosticoRede(c);
        else if (op!=0) printf("opcao invalida.\n");
    } while (op != 0);
}

void menuGerente(PGconn *c, int usuarioId) {
    int op = -1;
    do {
        printf("\n== AUTOSTOCK - GERENTE ==\n");
        printf("1 - cadastrar peca\n2 - entrada de pecas\n3 - baixa de pecas\n");
        printf("4 - listar\n5 - alterar preco\n6 - ver log\n");
        printf("7 - diagnostico de rede\n0 - sair\n");
        if (!lerNum("opcao: ", &op)) { op = -1; continue; }
        if (op==1) cadPeca(c, usuarioId);
        else if (op==2) movimentar(c, usuarioId, +1, "ENTRADA");
        else if (op==3) movimentar(c, usuarioId, -1, "BAIXA");
        else if (op==4) listPecas(c);
        else if (op==5) alterarPreco(c, usuarioId);
        else if (op==6) verLog(c);
        else if (op==7) diagnosticoRede(c);
        else if (op!=0) printf("opcao invalida.\n");
    } while (op != 0);
}

void menuAdmin(PGconn *c, int usuarioId) {
    int op = -1;
    do {
        printf("\n== AUTOSTOCK - ADMIN ==\n");
        printf("1 - listar usuarios\n2 - criar usuario\n3 - desativar usuario\n");
        printf("4 - reativar usuario\n5 - ver log\n6 - diagnostico de rede\n0 - sair\n");
        if (!lerNum("opcao: ", &op)) { op = -1; continue; }
        if (op==1) listarUsuarios(c);
        else if (op==2) criarUsuario(c, usuarioId);
        else if (op==3) mudarStatusUsuario(c, usuarioId, 0);
        else if (op==4) mudarStatusUsuario(c, usuarioId, 1);
        else if (op==5) verLog(c);
        else if (op==6) diagnosticoRede(c);
        else if (op!=0) printf("opcao invalida.\n");
    } while (op != 0);
}


/* ---------- fluxo principal: login -> troca senha -> menu por perfil ---------- */
int main(void) {
    PGconn *c = conectar();
    if (!c) return 1;

    int usuarioId, precisaTrocar;
    char perfil[21];

    if (!login(c, &usuarioId, perfil, &precisaTrocar)) {
        PQfinish(c);
        return 1;
    }
    logar(c, usuarioId, "LOGIN", "autenticacao bem-sucedida");

    if (precisaTrocar) trocarSenha(c, usuarioId);

   
    if (strcmp(perfil, "gerente") == 0)
        menuGerente(c, usuarioId);
    else if (strcmp(perfil, "estoquista") == 0)
        menuEstoquista(c, usuarioId);
    else if (strcmp(perfil, "admin") == 0)
        menuAdmin(c, usuarioId);
    else
        printf("perfil '%s' sem menu associado.\n", perfil);

    logar(c, usuarioId, "LOGOUT", "sessao encerrada");
    PQfinish(c);
    return 0;
}