"""Texts for the "Ei, KITTY!" wake phrase (Brazilian Portuguese).

Original lists written for this repository. Spellings steer the
phonemizers: the pt_BR voices read through eSpeak NG pt-br, the
en_US-libritts_r voices through en-us, so the English entries spell the
Brazilian pronunciation (both the plain "kiti" and the palatalized
"kitchi" common in many accents).
"""

POSITIVE_PT = [
    "Ei, Kitty", "Ei Kitty", "Ei, Kíti", "Ei, Quíti", "Ei, Kítchi", "Êi, Kitty", "Eii, Kitty",
]

# Checked with the pinned voice's phonemizer (en-us): "Eh" gives /eɪ/
# ("Ay" would give /aɪ/), "Kee tee" keeps the /t/ that en-us flaps in
# "Kitty", and "Keechee"/"Keetchy" give the palatalized /tʃi/.
POSITIVE_EN = [
    "Eh, Kee tee", "Eh Kee tee", "Eh, Keechee", "A, Keetchy", "Eh, Kee-chee", "Eh, Keetee",
]

# Close to the phrase but not it: the start alone, the name alone, other
# names after "ei", and common words that share its sounds.
NEAR_MISS = [
    "Ei", "Ei!", "E aí", "E aí, tudo bem?", "Aí", "Ei, você", "Ei, Kátia", "Ei, Kiko", "Ei, Kika",
    "Ei, Kelly", "Ei, Billy", "Ei, tia", "Ei, cidade", "Ei, quinta", "Ei, quem é?", "Ei, kit",
    "Kitty", "Quíti", "Kítchi", "Quite", "Kit", "Kiwi", "É aqui", "E aqui", "Aqui", "Ei, aqui",
    "Ei, cadê?", "Ei, Vitty", "Ei, chique", "Ei, quieto", "Ei, quilo", "Seis, quinze", "Lei, quite",
    "Rei, Kitty", "Dei, quito", "Pequeno", "Biscoito", "Pastel", "Cheque", "Quitanda", "Quietinho",
]

# Everyday speech, assistant requests and the kind of replies KITTY says.
GENERIC = [
    "Bom dia", "Boa tarde", "Boa noite", "Tudo bem?", "Obrigado", "Por favor", "Com licença",
    "Que horas são?", "Qual é a previsão do tempo?", "Toque uma música", "Pare", "Continue",
    "Aumente o volume", "Diminua o volume", "Abra a janela", "Feche a porta", "Acenda a luz",
    "Apague a luz", "Ligue a televisão", "Desligue o computador", "Me lembre amanhã às oito",
    "Qual é o meu nome?", "Onde fica Recife?", "Quanto é dois mais dois?", "Conte uma piada",
    "Eu moro em São Paulo", "Vamos almoçar", "Hoje está calor", "Amanhã vai chover",
    "Preciso ir ao mercado", "O café está pronto", "Cadê a chave?", "Já volto", "Até logo",
    "Pode repetir?", "Não entendi", "Sim", "Não", "Talvez", "Claro", "Certo", "Exatamente",
    "Um, dois, três, quatro, cinco", "Seis, sete, oito, nove, dez", "Segunda-feira", "Sexta-feira",
    "Janeiro", "Dezembro", "Meu nome é Helena", "Eu gosto de ler", "O gato dormiu no sofá",
    "A reunião começa às nove", "Vou sair um pouco", "Ligue para minha mãe", "Mande uma mensagem",
    "Olá, tudo bem com você?", "Estou bem, obrigado pela pergunta.", "Claro, posso ajudar com isso.",
    "Recife é uma cidade incrível.", "Desculpe, não entendi a pergunta.", "Aqui está a resposta.",
    "O computador está ligado", "A internet caiu", "Escreva um texto", "Leia meus emails",
    "Qual é a capital do Brasil?", "Brasília", "Rio de Janeiro", "Belo Horizonte", "Porto Alegre",
    "Eu acho que sim", "Eu acho que não", "Vamos ver", "Espera um pouco", "Agora não",
    "Que legal", "Muito bom", "Nossa", "Caramba", "Beleza", "Valeu", "Tchau",
]
