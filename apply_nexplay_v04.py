#!/usr/bin/env python3
"""Apply the NexPlay v0.04 Xbox Cloud launcher update to the public repo checkout.

Run from the repository root:
    python3 apply_nexplay_v04.py

This is a source update only. It does not compile the PS3 PKG or install GR33N.
"""
from pathlib import Path
import sys

ROOT = Path.cwd()
MAIN = ROOT / "source" / "main.c"
MAKEFILE = ROOT / "Makefile"
WORKFLOW = ROOT / ".github" / "workflows" / "main.yml"
README = ROOT / "README.md"


def replace_once(text: str, old: str, new: str, label: str) -> str:
    if old not in text:
        if new in text:
            print(f"[OK] {label}: ja aplicado")
            return text
        raise RuntimeError(f"Nao encontrei o trecho esperado para: {label}")
    if text.count(old) != 1:
        raise RuntimeError(f"Esperava exatamente uma ocorrencia para {label}; encontrei {text.count(old)}")
    print(f"[OK] {label}")
    return text.replace(old, new, 1)


def write(path: Path, content: str) -> None:
    path.write_text(content, encoding="utf-8", newline="\n")


def main() -> int:
    missing = [str(p.relative_to(ROOT)) for p in (MAIN, MAKEFILE, WORKFLOW) if not p.is_file()]
    if missing:
        print("ERRO: execute este script na raiz do repositorio Nexplay.")
        print("Arquivos ausentes: " + ", ".join(missing))
        return 2

    source = MAIN.read_text(encoding="utf-8")
    source = replace_once(
        source,
        "#include <sysutil/sysutil.h>\n",
        "#include <sysutil/sysutil.h>\n#include <sys/process.h>\n",
        "incluir API de lancamento de processo",
    ) if "#include <sys/process.h>" not in source else source

    source = replace_once(source, '#define VERSION "V0.03"', '#define VERSION "V0.04"', "versao exibida")
    source = replace_once(
        source,
        "    int show_help;\n} NexState;",
        "    int show_help;\n    int xbox_launch_error;\n} NexState;",
        "estado de erro do cliente Xbox",
    )
    source = replace_once(
        source,
        '    static const char *const xbox_items[] = {\n'
        '        "XBOX CLOUD GAMING - EM BREVE", "VOLTAR PARA HOME"\n'
        '    };',
        '    static const char *const xbox_items[] = {\n'
        '        "JOGAR XBOX CLOUD (GR33N 1.1.0)", "VOLTAR PARA HOME"\n'
        '    };',
        "botao real do Xbox Cloud",
    )
    source = replace_once(
        source,
        '        case PAGE_XBOX:\n'
        '            draw_list(b, "XBOX CLOUD GAMING",\n'
        '                      xbox_items, 2,\n'
        '                      "SERVICO AINDA NAO DISPONIVEL");\n'
        '            break;',
        '        case PAGE_XBOX:\n'
        '            draw_list(b, "XBOX CLOUD GAMING",\n'
        '                      xbox_items, 2,\n'
        '                      app.xbox_launch_error\n'
        '                        ? "GR33N NAO ENCONTRADO - INSTALE O PKG"\n'
        '                        : "REQUER GR33N 1.1.0 INSTALADO NO PS3");\n'
        '            break;',
        "mensagem da tela Xbox",
    )
    source = replace_once(
        source,
        '    if (app.page == PAGE_SETTINGS) {\n'
        '        if (app.selected == 0)\n'
        '            app.sound = !app.sound;\n'
        '        else if (app.selected == 1)\n'
        '            app.animations = !app.animations;\n'
        '        else if (app.selected == 2)\n'
        '            app.fps_priority = !app.fps_priority;\n'
        '        else\n'
        '            home();\n'
        '        return;\n'
        '    }\n\n'
        '    /* Telas de servico/biblioteca/colecoes:',
        '    if (app.page == PAGE_SETTINGS) {\n'
        '        if (app.selected == 0)\n'
        '            app.sound = !app.sound;\n'
        '        else if (app.selected == 1)\n'
        '            app.animations = !app.animations;\n'
        '        else if (app.selected == 2)\n'
        '            app.fps_priority = !app.fps_priority;\n'
        '        else\n'
        '            home();\n'
        '        return;\n'
        '    }\n\n'
        '    /* Xbox Cloud: delega o streaming ao cliente nativo GR33N.\n'
        '       O GR33N precisa estar instalado no HDD do PS3. */\n'
        '    if (app.page == PAGE_XBOX) {\n'
        '        if (app.selected == 0) {\n'
        '            int spawn_result = sysProcessExitSpawn2(\n'
        '                "/dev_hdd0/game/GR33N0PS3/USRDIR/EBOOT.BIN",\n'
        '                NULL, NULL, NULL, 0, 1001,\n'
        '                SYS_PROCESS_SPAWN_STACK_SIZE_1M);\n'
        '            app.xbox_launch_error = (spawn_result != 0);\n'
        '        } else {\n'
        '            home();\n'
        '        }\n'
        '        return;\n'
        '    }\n\n'
        '    /* Telas de servico/biblioteca/colecoes:',
        "abrir GR33N ao selecionar Xbox Cloud",
    )
    write(MAIN, source)

    makefile = MAKEFILE.read_text(encoding="utf-8")
    makefile = replace_once(makefile, "TITLE := NexPlay v0.02", "TITLE := NexPlay v0.04", "titulo do PKG")
    makefile = replace_once(makefile, "APP_VER := 00.02", "APP_VER := 00.04", "versao do PARAM.SFO")
    write(MAKEFILE, makefile)

    # O workflow v0.04 ja e fornecido separadamente no ZIP e substituido
    # manualmente pelo usuario antes de executar este atualizador.
    # Nao tentar editar o workflow aqui: isso causava falha porque o novo
    # arquivo ja nao contem o nome antigo do artefato v0.03.

    if README.is_file():
        readme = README.read_text(encoding="utf-8")
        optional_replacements = [
            ("Versao atual: v0.03", "Versao atual: v0.04"),
            ("Versão atual: v0.03", "Versão atual: v0.04"),
            ("O que ja existe (v0.03)", "O que ja existe (v0.04)"),
            ("O que já existe (v0.03)", "O que já existe (v0.04)"),
            ("NexPlay-v0.03-PKG", "NexPlay-v0.04-PKG"),
            ("Telas de Xbox Cloud Gaming, GeForce NOW e YouTube (so a interface, os servicos ainda nao funcionam)",
             "Tela Xbox Cloud: X abre o cliente nativo GR33N 1.1.0 instalado separadamente; GeForce NOW e YouTube continuam como telas visuais."),
            ("Telas de Xbox Cloud Gaming, GeForce NOW e YouTube (só a interface, os serviços ainda não funcionam)",
             "Tela Xbox Cloud: X abre o cliente nativo GR33N 1.1.0 instalado separadamente; GeForce NOW e YouTube continuam como telas visuais."),
        ]
        for old, new in optional_replacements:
            if old in readme:
                readme = readme.replace(old, new, 1)
        note = (
            "\n\n## Integracao Xbox Cloud (v0.04)\n\n"
            "A opcao **JOGAR XBOX CLOUD** abre o cliente nativo GR33N instalado no PS3 em "
            "`/dev_hdd0/game/GR33N0PS3/USRDIR/EBOOT.BIN`. O NexPlay nao incorpora o motor de streaming: "
            "o GR33N e um aplicativo separado e precisa ser instalado antes.\n\n"
            "Cliente recomendado: GR33N 1.1.0 — https://github.com/actuallyniaxx/GR33N/releases/latest\n\n"
            "A versao 1.1.0 ainda documenta travamentos/tela preta durante algumas sessoes; portanto, "
            "a integracao de lancamento nao significa estabilidade garantida do streaming.\n"
        )
        if "## Integracao Xbox Cloud (v0.04)" not in readme:
            readme = readme.rstrip() + note
        write(README, readme)

    print("\nAtualizacao NexPlay v0.04 aplicada.")
    print("Proximo passo: rode o workflow 'Build NexPlay PS3 PKG' e teste no PS3 real.")
    print("Dependencia: instale GR33N 1.1.0 antes de selecionar JOGAR XBOX CLOUD.")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except Exception as exc:
        print(f"ERRO: {exc}", file=sys.stderr)
        print("Nenhum proximo arquivo foi alterado depois do ponto da falha.", file=sys.stderr)
        raise SystemExit(1)
