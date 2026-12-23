# PSIIModern 1.1.1 para Windows x64

[Baixar o ZIP para Windows](https://github.com/carbiecarbie/psiimodern/releases/download/v1.1.1/PSIIModern-1.1.1-Windows-x64.zip) · [Guia do jogador](play.pt-BR.md) · [English](release.md)

A versão 1.1 traz novas formas de ver **Phantasy Star II**. A aventura continua a mesma: regras, sorte, ritmo e música originais. Tudo o que é novo começa desligado, menos a imagem mais nítida quando o Windows usa escala na tela.

## Correções da 1.1.1

- **3D e efeito CRT recusados em algumas placas de vídeo.** A versão 1.1.0 podia dizer que faltava o OpenGL 3.3 mesmo quando a placa o tinha, como foi [relatado](https://github.com/carbiecarbie/psiimodern/issues/1) em uma AMD Radeon. O jogo exigia um recurso que muitos drivers da AMD no Windows não oferecem. Agora não exige mais.
- **Aviso mais claro.** Se não for possível ligar o 3D ou o efeito CRT, o jogo agora mostra o motivo.

A correção foi verificada com drivers simulados e em uma placa NVIDIA. Ela não foi testada em uma placa AMD. Se o aviso ainda aparecer, [envie o motivo que ele mostra](https://github.com/carbiecarbie/psiimodern/issues/new/choose).

## Novidades da 1.1

- **Batalhas em 3D.** Todas as lutas, montadas na hora com as imagens do seu cartucho. Aperte **B** ou clique no analógico esquerdo para alternar, até no meio de um ataque. [Saiba mais](play.pt-BR.md#batalhas-em-3d)
- **Exploração em 3D.** Cidades, labirintos, cavernas e o mundo aberto ganham altura, luz e sombra. O atalho é o mesmo. [Saiba mais](play.pt-BR.md#exploração-em-3d)
- **Nova interface do jogo.** Opcional, para falas, menus e combate, com barras de HP animadas e consulta às bolsas do grupo. Aperte **V** ou **Y** para alternar. [Saiba mais](play.pt-BR.md#interface-do-jogo)
- **Imagem e som.** Tamanho da imagem (**Exata**, **Ajustada** ou **TV 4:3**), efeito CRT **Monitor** ou **TV** e controle de volume.
- **Tela cheia.** Agora é sempre uma janela sem bordas, então dá para passar a outro programa na hora.

## O que mudou em relação à 1.0.0

A opção **Transparência** saiu. Suas partidas salvas e ajustes continuam valendo. Se a transparência estava ligada, ela apenas deixa de existir.

## Antes de jogar

- Use sua própria **ROM dos EUA ou da Europa**, sem modificações, na primeira edição ou na Rev A. Extraia o ZIP inteiro em uma pasta nova, abra `psiimodern.exe` e escolha **Selecionar ROM**.
- O 3D e o efeito CRT precisam de uma placa de vídeo com **OpenGL 3.3**. Sem ela, o jogo mantém a imagem original. Os testes foram feitos em uma placa NVIDIA. Placas AMD e Intel e computadores modestos não foram testados.
- O som pode falhar por um instante se outros programas estiverem ocupando o processador, mais facilmente em 4×.
- As duas ROMs usam os mesmos quatro espaços. [Guarde uma cópia do perfil](play.pt-BR.md#partidas-salvas) antes de atualizar, se quiser poder voltar atrás.

[Código-fonte](https://github.com/carbiecarbie/psiimodern/releases/download/v1.1.1/PSIIModern-1.1.1-Source.zip) · [Compilação](build.md) · [Créditos e licenças](credits.md) · [Curiosidades do jogo original](original-quirks.md)
