# NexPlay

Launcher homebrew para PlayStation 3, feito em C com PSL1GHT e PS3DEV. A interface é desenhada direto no RSX e usa só o DualShock 3.

> **Versão atual: v0.03 (em desenvolvimento).** Ainda não foi testada em um PS3 real. O projeto está em fase inicial.

## Inspiração

O visual e a organização das telas se inspiram no estilo do PlayStation 5 e em apps de hub de jogos para PS3, como o DeepPlay, com base nas notas de versão públicas dele. Todo o código, os desenhos e o nome NexPlay são originais. Nenhum código nem arquivo do DeepPlay foi usado.

## O que já existe (v0.03)

- Tela de abertura (splash) de 3 segundos
- Escolha de perfil e tela de boas-vindas
- Home com abas **JOGOS** e **MIDIA** e navegação por cards
- Telas de Biblioteca, Coleções, Configurações e Centro de Controle
- Telas de Xbox Cloud Gaming, GeForce NOW e YouTube (**só a interface, os serviços ainda não funcionam**)
- Framebuffer duplo com VSync

## O que ainda NÃO existe

- Xbox Cloud Gaming, GeForce NOW e YouTube funcionando
- Login em contas
- Sons e animações (as opções nas Configurações ainda não têm efeito)
- Biblioteca de jogos real
- Carregamento de imagens PNG dentro do app
- Texto com acentos

## Controles

| Botão | Ação |
|---|---|
| D-PAD | Navegar |
| X | Confirmar / entrar |
| O | Voltar |
| START | Abrir/fechar Centro de Controle (onde fica "Sair") |
| SELECT | Mostrar/ocultar a barra de ajuda |
| L1 / R1 | Trocar de aba na Home |

## Compatibilidade

Alvo: PS3 Fat, Slim e Super Slim com HEN 4.91 a 4.93 ou CFW compatível. **Ainda sem testes confirmados em console.**

## Como compilar

O projeto compila pelo GitHub Actions, sem precisar de computador:

1. Abra a aba **Actions** do repositório.
2. Escolha **Build NexPlay PS3 PKG** e toque em **Run workflow**.
3. Ao terminar, baixe o artefato **NexPlay-v0.03-PKG**.
4. Copie o `.pkg` para um pendrive e instale pelo Package Manager do PS3.

Compilação local: instale o PS3DEV e o PSL1GHT, defina `PS3DEV` e `PSL1GHT` e rode `make pkg`.

## Estrutura

```
.github/workflows/main.yml   compilação automática
source/main.c                código do app
Makefile                     configuração do PSL1GHT
ICON0.PNG                    ícone do PKG (320x176)
```

## Roadmap

- [ ] Validar v0.03 em PS3 real (HEN)
- [ ] Carregar imagens PNG (ícones e capas)
- [ ] Texto com acentos
- [ ] Efeitos sonoros
- [ ] Animações suaves
- [ ] Rede e login
- [ ] Integração com serviços de nuvem, dentro do que o hardware do PS3 permitir

## Aviso

NexPlay é um projeto independente, sem vínculo com Sony, Microsoft, NVIDIA, Google ou com o DeepPlay. PlayStation, PS3, Xbox, GeForce NOW e YouTube são marcas de seus respectivos donos. Use por sua conta e risco.
