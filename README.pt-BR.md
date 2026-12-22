# ![PSIIModern · Phantasy Star II](docs/images/PSIIModern.png)

<h3 align="center">🌐 <a href="README.md">Read in English</a></h3>

**[Baixar para Windows x64](https://github.com/carbiecarbie/psiimodern/releases/download/v1.1.0/PSIIModern-1.1.0-Windows-x64.zip)** · [Baixar o trailer da versão 1.1.0 (MP4, 40 segundos)](https://github.com/carbiecarbie/psiimodern/releases/download/v1.1.0/PSIIModern-1.1.0-Trailer-PT-BR.mp4) · [Guia do jogador](docs/play.pt-BR.md) · [Novidades da 1.1](docs/release.pt-BR.md)

Jogue **Phantasy Star II em português do Brasil** no Windows, do sonho de Rolf até o fim da aventura. Na versão 1.1, você pode **lutar e explorar em 3D** com a arte original do Mega Drive.

Nas batalhas, a câmera acompanha os ataques. Durante a exploração, os prédios de Paseo e as paredes dos labirintos ganham altura e projetam sombras. As regras, o ritmo e a música continuam os mesmos.

O PSIIModern já vem com uma **nova tradução feita a partir do japonês**. [Veja como ativá-la em 20 segundos (vídeo)](https://github.com/carbiecarbie/psiimodern/releases/download/v1.1.0/PSIIModern-Portuguese.mp4).

Para jogar com a nova tradução, basta ter a sua **ROM dos EUA ou da Europa** (primeira edição ou Rev A), sem modificações e descompactada.

| [Batalhas em 3D](docs/play.pt-BR.md#batalhas-em-3d) | [Exploração em 3D](docs/play.pt-BR.md#exploração-em-3d) |
| :---: | :---: |
| ![Uma luta vista em 3D](https://github.com/carbiecarbie/psiimodern/releases/download/v1.1.0/PSIIModern-Battle-3D.png) | ![Uma cidade vista em 3D](https://github.com/carbiecarbie/psiimodern/releases/download/v1.1.0/PSIIModern-Explore-3D.png) |

O jogo começa com a imagem original. Para alternar entre ela e o 3D, aperte **B no teclado** ou clique no **analógico esquerdo** durante uma luta ou enquanto explora. O jogo guarda cada escolha separadamente.

O **efeito CRT** simula uma tela de tubo tanto na visão original quanto em 3D. Em **Opções → Imagem e som**, escolha **Monitor** para linhas mais nítidas ou **TV** para cores mais suaves.

| Exploração | Tradução brasileira | Caminho de volta |
| :---: | :---: | :---: |
| ![Rolf e Nei na cidade](https://github.com/carbiecarbie/psiimodern/releases/download/v1.1.0/PSIIModern-Town.png) | ![Conversa em português entre Rolf e Nei](https://github.com/carbiecarbie/psiimodern/releases/download/v1.1.0/PSIIModern-Dialogue-PT-BR.png) | ![Mapa com setas indicando a rota de volta à entrada](https://github.com/carbiecarbie/psiimodern/releases/download/v1.1.0/PSIIModern-Map-PT-BR.png) |

## Como começar

1. Extraia o ZIP inteiro para uma pasta e abra `psiimodern.exe`.
2. Se o aplicativo abrir em inglês, pressione **L**. Em **Selecionar ROM**, aperte **Enter** e escolha o arquivo descompactado.
3. Para jogar em português, vá a **Opções → Texto**, escolha **Português · Do japonês** com as setas e aperte **Enter**. Abra o arquivo `.psiitext` da pasta `translations`.
4. Se estiver nas opções, volte com **Esc**. Escolha **Jogar** e aperte **Enter** na tela de título. No jogo, use as **setas** para andar e **D** para confirmar.

Vai jogar com controle? Use **A** para confirmar no aplicativo. Dentro do jogo, **B** faz o papel do botão C do Mega Drive. Você pode [trocar os botões](docs/play.pt-BR.md#controles) em **Opções → Controles**.

**Novidade da 1.1.** Uma [interface opcional para falas, menus e combate](docs/play.pt-BR.md#interface-do-jogo). Pressione **V** no teclado ou **Y** no controle para alternar durante a partida.

## O que dá para ajustar

O jogo começa com as regras originais. Abra **Opções** antes de jogar ou aperte **F1** quando puder andar livremente.

- **Mapa dos labirintos.** Ative o mapa antes de entrar e o jogo vai desenhá-lo enquanto você anda. Abra com **M** para marcar uma bifurcação ou encontrar o caminho de volta à entrada.
- **Velocidade.** Use **Tab** para alternar entre 1×, 2× e 4×. A música continua no ritmo de sempre.
- **Batalhas.** Escolha a frequência dos encontros aleatórios e quanto quer ganhar de experiência e mesetas. As batalhas da história continuam acontecendo.
- **Imagem e som.** Escolha o tamanho da imagem, o efeito CRT e o volume.
- **Tradução da TecToy.** Se você tem a ROM brasileira, também pode [usar o texto dessa edição](docs/play.pt-BR.md#idiomas).

[Consultar controles, partidas salvas e demais opções](docs/play.pt-BR.md) · [Baixar o trailer da versão 1.0.0 (MP4)](https://github.com/carbiecarbie/psiimodern/releases/download/v1.1.0/PSIIModern-Trailer-PT-BR.mp4)

## Por dentro do jogo

O PSIIModern é um projeto de fãs com código aberto. O jogo foi reescrito em C++ e usa a sua ROM para carregar os gráficos, os mapas, as músicas e os textos originais. Você não precisa instalar um emulador.

Quer saber quando uma batalha começa ou como o jogo calcula as recompensas? Os [guias sobre o funcionamento do jogo](docs/how-it-works/README.md) e as [instruções de compilação](docs/build.md) estão em inglês.

[Como contribuir](CONTRIBUTING.md) · [Relatar um problema](https://github.com/carbiecarbie/psiimodern/issues/new/choose) · [PSModern, o primeiro jogo da série](https://github.com/carbiecarbie/psmodern)

Código sob a [licença GPL-3.0 ou posterior](LICENSE). [Créditos e licenças](docs/credits.md). Phantasy Star é uma marca da SEGA. Este projeto não tem vínculo com a SEGA.
