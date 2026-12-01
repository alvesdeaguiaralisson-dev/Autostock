-- AutoStock: script unico (tabelas + gerente + 7 estoquistas FICTICIOS).

CREATE EXTENSION IF NOT EXISTS pgcrypto;

CREATE TABLE IF NOT EXISTS usuarios (
    id SERIAL PRIMARY KEY,
    login VARCHAR(30) UNIQUE NOT NULL,
    nome_completo VARCHAR(100),
    senha_hash VARCHAR(64) NOT NULL,
    perfil VARCHAR(20) NOT NULL,
    ativo BOOLEAN DEFAULT TRUE,
    trocar_senha BOOLEAN DEFAULT TRUE
);

CREATE TABLE IF NOT EXISTS pecas (
    id SERIAL PRIMARY KEY,
    codigo VARCHAR(20) UNIQUE NOT NULL,
    nome VARCHAR(100) NOT NULL,
    distribuidora VARCHAR(100),
    quantidade INT NOT NULL DEFAULT 0 CHECK (quantidade >= 0),
    preco NUMERIC(10,2) NOT NULL
);

CREATE TABLE IF NOT EXISTS log_acoes (
    id SERIAL PRIMARY KEY,
    usuario_id INT REFERENCES usuarios(id),
    acao VARCHAR(50) NOT NULL,
    detalhe VARCHAR(255),
    data_hora TIMESTAMP DEFAULT CURRENT_TIMESTAMP
);


ALTER TABLE usuarios ADD COLUMN IF NOT EXISTS nome_completo VARCHAR(100);
ALTER TABLE pecas    ADD COLUMN IF NOT EXISTS distribuidora VARCHAR(100);

INSERT INTO usuarios (login, nome_completo, senha_hash, perfil, ativo, trocar_senha)
VALUES ('admin', 'Administrador do Sistema',
        encode(digest('admin123', 'sha256'), 'hex'), 'admin', TRUE, TRUE)
ON CONFLICT (login) DO UPDATE
    SET perfil = 'admin', nome_completo = 'Administrador do Sistema';

-- gerente separado, para o sistema nao ficar sem ninguem nesse perfil
INSERT INTO usuarios (login, nome_completo, senha_hash, perfil, ativo, trocar_senha)
VALUES ('gerente', 'Gerente do Sistema',
        encode(digest('Geren@123', 'sha256'), 'hex'), 'gerente', TRUE, TRUE)
ON CONFLICT (login) DO NOTHING;

-- estoquistas: mesmo INSERT ... SELECT de antes, mas o final vira:
-- era DO UPDATE: resetava senha e reativava usuario
-- 7 estoquistas ficticios com senha padrao ('Mudar@123').
-- trocar_senha = TRUE obriga a trocar a senha no 1o acesso.
INSERT INTO usuarios (login, nome_completo, senha_hash, perfil, ativo, trocar_senha)
SELECT t.login,
       t.nome,
       encode(digest('Mudar@123', 'sha256'), 'hex'),
       'estoquista',
       TRUE,
       TRUE
FROM (VALUES
    ('ana.lima',       'Ana Beatriz Lima Souza'),
    ('bruno.martins',  'Bruno Henrique Martins'),
    ('carla.mendes',   'Carla Regina Mendes Duarte'),
    ('diego.ferraz',   'Diego Augusto Ferraz'),
    ('elisa.nogueira', 'Elisa Maria Nogueira Prado'),
    ('fabio.cardoso',  'Fábio Luiz Cardoso'),
    ('gabriela.rocha', 'Gabriela Santos Rocha')
) AS t(login, nome)

ON CONFLICT (login) DO UPDATE
    SET senha_hash = EXCLUDED.senha_hash,
        ativo = TRUE,
        trocar_senha = TRUE;




