# Contributing to PSIIModern

[Report a problem](https://github.com/carbiecarbie/psiimodern/issues/new/choose) · [Player guide](docs/play.md) · [Build instructions](docs/build.md)

Reports in English or Brazilian Portuguese are welcome. A few details about where you were in the game and what you pressed often help more than a long log.

**Keep game files and personal information off GitHub.** Don’t attach ROMs, save files, profiles, memory dumps, extracted game data or disassembly. A cartridge revision or SHA-1 is enough. Remove local paths and account names from error messages. Flag spoilers before describing late-game events.

## Reporting a difference

Which edition were you playing? Where was the party? What happened, and what did you expect? Include the program version, Windows version or phone model, text edition and relevant settings. If you can reproduce the problem, describe the shortest sequence that leads to it.

If you’re reporting a sound problem, mention the game speed and whether the issue also happens at 1×. For a controller problem, include the model and any buttons you reassigned.

## Suggesting a change

Describe what you want to do in the game and where you get stuck. For example, a suggestion about finding a route in a dungeon is easier to discuss with an example of the passage or floor involved.

## Sending code

Start with the [build guide](docs/build.md). Keep a pull request focused on one change. For a gameplay change, describe how the original cartridge behaves and how to reproduce it. A change to timing can affect input, sound and the next encounter even when the picture looks right.

Keep optional features off by default. Check the original settings as well as the changed path. Include a regression test where possible and say which [checks](docs/development.md) you ran. It’s fine to say when you haven’t run the cartridge comparisons.

Write new code from your understanding of the behavior. Reference the US/Europe Rev A cartridge by address. Leave game data, original instructions, external source trees, recordings of game output and private research out of the patch. Check any file ending in `.md` before adding it, since Mega Drive ROMs sometimes use the same extension as Markdown.

## Em português

Pode escrever em português. Diga em que parte do jogo estava, quais botões apertou e o que aconteceu. Informe a versão do PSIIModern, a edição usada e as opções relevantes. Para dúvidas sobre a tradução, indique a cena e quem está falando.

Não anexe ROMs, partidas salvas, arquivos do perfil ou dados extraídos do jogo. Se precisar identificar a ROM, basta informar a edição ou o [código SHA-1](docs/play.pt-BR.md#dúvidas-frequentes). Antes de enviar uma mensagem de erro, retire seu nome de usuário e os caminhos de pastas pessoais.
