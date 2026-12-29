# GitHub и PR

Репозиторий: https://github.com/madmazoku/VulkanTest (public). Основная ветка — master.

## Начальная загрузка

Первый коммит опубликован; начальная проверка CI выявила необходимость исключить устаревший
Android SDK-пакет tools из setup-android. Для него явно выбран platform-tools. Первый коммит создаёт исходный master
и является bootstrap-исключением из обычного PR-процесса. Не создавать пустые/фиктивные PR.

После разрешённого первого push дождаться CI / Required checks, затем:

```powershell
python out/configure-github.py --repo madmazoku/VulkanTest
python out/configure-github.py --repo madmazoku/VulkanTest --apply
```

Это временный локальный скрипт: out/ исключён из Git, поэтому в новом клоне его не будет.
Первый вызов — dry run. Скрипт требует существующий master и успешный Required checks
от настоящего GitHub Actions app; без этого настройки не применяет. Защиту нельзя полностью
проверить в пустом репозитории, где нет ветки и check runs.

## Защита master

- Изменения только через PR; для одного разработчика не требуем одобрения второго человека.
- Обязателен статус Required checks от GitHub Actions, объединяющий все задания CI.
- Strict / Require branches to be up to date before merging.
- Настройки распространяются на администраторов, force push и удаление master запрещены.
- Используется обычный merge commit; squash/rebase merge отключены.
- Рабочие ветки после слияния сохраняются.

Workflow master-current проверяет настоящий SHA ветки PR. Проверка синтетического
Actions merge-коммита была бы недостаточной: он уже содержит базовую ветку по построению.
Если master продвинулся, обновить рабочую ветку обычным merge origin/master и дождаться нового CI.
Две проверки дополняют друг друга: серверная strict-политика закрывает гонку изменения master
после проверки ancestry. Не использовать --admin и не отключать проверки ради слияния.

## CI

ci.yml запускается на PR в master и вручную. После слияния он не повторяется: ветка PR обязана
содержать текущий master, поэтому сливается ровно то, что уже проверено. Проверяет формат, документы,
версии, распространённые секреты, actionlint и Git ancestry и вызывает build.yml для Windows/Linux/Android.
В PR все платформы собираются в Debug и Release, у Android в Release собирается только нативная часть без подписи.
Тесты C++ проходят на Windows и в обеих сборках Linux. Релизный тег собирает и проверяет Release.
Required checks выполняется даже после ошибки другого задания и явно требует success,
а не воспринимает skipped как успешную сборку. Стабильное имя этого задания используется защитой.

Release workflow запускается только тегом. Подпись выдаётся только release build job;
обычные PR не получают секретов. Права contents:write есть только у задания публикации.
Actions и образ Steam SDK закреплены по SHA/digest. Репозиторий содержит только ссылки
на submodules; checkout сборок использует recursive.

## Навык

[add-to-master](../.agents/skills/add-to-master/SKILL.md) адаптирован из media_mcp под этот проект.
Он используется при явно запрошенной публикации изменений, а не при обычном редактировании кода.
Релизный тег не создаётся автоматически при merge PR.

Android signing secrets уже загружены в madmazoku/VulkanTest; сами значения не входят в репозиторий.
