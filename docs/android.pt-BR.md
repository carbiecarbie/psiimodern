# Como jogar PSIIModern no Android (beta)

[Início](../README.pt-BR.md) · [English](android.md) · [Instalar](#instalar) · [Controles](#controles) · [3D](#visão-em-3d) · [Partidas salvas](#partidas-salvas) · [Limites](#limites-da-beta)

A versão de Android roda o mesmo jogo da [versão de Windows](play.pt-BR.md), com botões na tela. Esta página trata do que muda no celular.

## O que você precisa

- Um celular ou tablet com **Android 7.0 ou mais novo** e processador ARM de 64 bits. Quase todo celular dos últimos anos tem um.
- A sua **ROM dos EUA ou da Europa**, primeira edição ou revisão A, sem modificações, guardada no celular. [Qual ROM funciona?](play.pt-BR.md#dúvidas-frequentes)

Esta versão foi testada em um Galaxy S24 Ultra. Um Galaxy A54 rodou uma versão anterior. Outros celulares devem funcionar, mas ninguém experimentou ainda.

## Instalar

1. No celular, [baixe o aplicativo](https://github.com/carbiecarbie/psiimodern/releases/download/v1.2.0-beta.1/PSIIModern-1.2.0-beta.1-Android-arm64.apk). As outras versões ficam na [página de downloads](https://github.com/carbiecarbie/psiimodern/releases).
2. Abra o arquivo baixado. O Android pergunta se o navegador pode instalar aplicativos. Permita, volte e escolha **Instalar**.
3. Abra o **PSIIModern**. Toque em **C** na opção **Selecionar ROM** e escolha o seu arquivo.
4. Escolha **Jogar** e toque em **Start** na tela de título.

**A ROM não aparece na lista?** Toque no menu do canto superior esquerdo do seletor, escolha o nome do seu celular e entre na pasta onde a guardou. A lista de Downloads pode mostrar como vazia uma pasta que veio pelo cabo USB.

O aplicativo guarda uma cópia da ROM, então depois você pode mover ou apagar o arquivo original. Ele não pede nenhuma permissão e não usa a internet.

**Para atualizar**, instale o arquivo novo por cima da versão antiga. Não desinstale antes. [Desinstalar apaga as partidas salvas](#partidas-salvas).

Em 2027, o Google pretende [exigir mais um passo](https://developer.android.com/developer-verification/guides/faq) antes que o Android instale aplicativos de quem não tem cadastro com ele. Este projeto não tem.

## Controles

**A**, **B** e **C** são os botões do Mega Drive. **C** confirma e **B** volta na maioria dos menus. Toque em **C** enquanto anda para abrir o menu do grupo.

| Botão | O que faz |
| --- | --- |
| Direcional | Andar. Você pode deslizar o polegar sem tirá-lo da tela. |
| Start | Start, ou pausar na cidade |
| Opções | Abre os ajustes quando dá para andar livremente. Nas outras horas fica apagado. |
| 1×, 2×, 4× | Muda a velocidade |
| Bolsas | Mostra as bolsas do grupo, na [interface nova](play.pt-BR.md#interface-do-jogo) |
| Mapa | Abre o [mapa da dungeon](play.pt-BR.md#como-usar-o-mapa), depois que você o ativa em Opções |

Nos menus do aplicativo, no mapa e nas bolsas, os mesmos botões mostram o que fazem ali. Segure o celular em pé ou deitado. Os botões se ajeitam e nunca cobrem a imagem original.

- **O Voltar do Android** volta nos menus, no mapa e nas bolsas. Enquanto você anda, ele abre as Opções. Ele nunca fecha o jogo.
- **Se deslizar da borda não voltar nem sair**, deslize de novo. A primeira vez só mostra as barras do Android, para que um polegar perto da borda não interrompa uma batalha.
- **Para escolher entre a interface Original e a Nova**, abra **Opções → Interface e 3D → Interface do jogo**.
- **Com um controle ou teclado**, os botões somem da tela no primeiro aperto. O primeiro toque só traz os botões de volta. [Todos os atalhos](play.pt-BR.md#controles) funcionam como no Windows. Com um controle conectado, **Opções → Controle** permite trocar os botões dele.

## Jogar em português

O aplicativo segue o idioma do celular, e o jogo começa em inglês. Troque qualquer um dos dois em **Opções → Idioma**. No primeiro menu, **A** também troca o do aplicativo.

Para ler a história em português, baixe no celular a [tradução feita do japonês](https://github.com/carbiecarbie/psiimodern/raw/main/translations/PSIIModern-pt-BR-2.psiitext). Depois abra **Opções → Idioma**, desça até **Texto do jogo**, escolha **Português · Do japonês** e selecione esse arquivo. A sua ROM brasileira da TecToy também serve. [Mais sobre as edições](play.pt-BR.md#idiomas)

## Visão em 3D

> A beta que está para baixar hoje, a 1.2.0-beta.1, ainda não tem o 3D. Ele chega na próxima versão.

As [batalhas](play.pt-BR.md#batalhas-em-3d) e a [exploração](play.pt-BR.md#exploração-em-3d) podem ser vistas em 3D, como no Windows. Ordens, sorte, ritmo e som continuam iguais. As duas começam desligadas. Ligue em **Opções → Interface e 3D**, em **Visão das batalhas** e **Visão da exploração**.

- **Com o celular deitado**, a batalha em 3D ocupa a tela toda, atrás dos botões. **Em pé**, ela fica acima deles.
- **A Qualidade do 3D** começa em **Leve**. Nos nossos testes, ela acompanhou o jogo em 1× e 2× no S24 Ultra e no A54. **Alta** acrescenta reflexos, brilho e bordas suaves, e foi demais para o A54.
- **O Ajuste automático** começa ligado. Se o celular não conseguir manter o jogo na velocidade certa, o aplicativo passa de Alta para Leve e depois para a imagem original. A sua escolha continua guardada, e as Opções avisam quando o 3D está reduzido. Uma velocidade menor traz o 3D de volta, se ele couber nela. Para tentar de novo na mesma velocidade, escolha a visão outra vez ou reabra o aplicativo.
- **Requisitos.** O 3D precisa do OpenGL ES 3. Sem ele, o aplicativo diz o motivo e mantém a imagem original.

## Sair e voltar

O jogo para, em silêncio, quando você troca de aplicativo, bloqueia a tela ou recebe uma ligação. Ao voltar, ele continua do mesmo ponto. Com a tela dividida, ele segue rodando.

**Salve no balcão de gravação antes de sair por muito tempo.** O Android pode fechar um aplicativo que está há um tempo fora da tela, e você volta à última partida salva. As partidas salvas e os ajustes não são afetados.

## Partidas salvas

Os quatro espaços e as descobertas do mapa ficam na pasta do próprio aplicativo. **Desinstalar o aplicativo ou limpar os dados dele apaga tudo.** De vez em quando, copie para um computador.

Para levar o progresso do celular para o Windows ou do Windows para o celular:

1. Salve no balcão de gravação do jogo. Feche o jogo nos dois lados. No celular, escolha **Sair** no primeiro menu ou tire o aplicativo da lista de recentes.
2. Ligue o celular ao computador com um cabo USB. No celular, toque na notificação do USB e escolha transferir arquivos.
3. No Explorador de Arquivos, abra o celular e entre em **Armazenamento interno → Android → data → org.psiimodern.game → files**. A pasta passa a existir depois que você abre o aplicativo uma vez.
4. No computador, pressione **Win + R**, cole `%APPDATA%\PSIIModern\shared` e aperte **Enter**.
5. Guarde uma cópia das duas pastas em outro lugar. Copiar por cima de uma partida salva substitui os quatro espaços.
6. Copie `psii.sav` para a outra pasta e, se existir, `maps.dat` junto. Se o Windows avisar que já há um arquivo com o mesmo nome, escolha **Copiar e Substituir**.

Deixe `launcher.txt` onde está. Ele guarda os ajustes e os caminhos de cada aparelho. O gerenciador de arquivos do próprio celular quase nunca consegue abrir essa pasta.

## Limites da beta

- **Sem efeito CRT.** Por enquanto ele só existe no Windows.
- **4× é demais para muitos celulares.** No A54 o som falha. Em 1× e 2× ele acompanha. O S24 Ultra também aguenta 4×, mas, depois de alguns minutos seguidos, o som dele pode falhar. Se o 2× engasgar, desligue a economia de energia do celular.
- **Sem pausa que fica guardada.** O jogo não grava o ponto exato em que você parou. Salve no balcão de gravação.

## Relatar um problema

[Abra um relato](https://github.com/carbiecarbie/psiimodern/issues/new/choose) com o modelo do celular e o que você estava fazendo. A pasta das partidas salvas também tem o `report.txt`, sobre a última vez que você abriu o jogo, e o `report-previous.txt`, sobre a vez anterior. Eles trazem o modelo do celular e a versão do Android, o aparelho de som, a velocidade do jogo e os erros. Anexe o que corresponder ao problema. Nunca anexe ROMs nem as suas partidas salvas.
