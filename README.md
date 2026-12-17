# Observability и Custom Logger на C++20

## Структура проекта

| Каталог | Содержимое |
| --- | --- |
| [src/observability](src/observability) | HTTP-сервис, метрики Prometheus и интеграция с Azure |
| [src/logging](src/logging) | Библиотека `custom_logger` |
| [src/common](src/common) | HTTP-сервер, сетевой клиент и очередь фоновых задач |
| [monitoring](monitoring) | Конфигурация Prometheus, Alertmanager, Grafana, Loki и Promtail |
| [examples/logging](examples/logging) | Демонстрационный HTTP-сервис логгера |
| [tools](tools) | Генератор нагрузки |
| [tests](tests) | Тесты HTTP, логирования и отправки телеметрии |

## Запуск стека

Из корня проекта в Linux с Docker Compose выполните

```sh
docker compose up -d --build
curl 'http://localhost:3000/call?partner=demo'
curl 'http://localhost:3000/call?partner=demo&error=true'
curl 'http://localhost:3000/nocall?partner=demo'
curl http://localhost:3000/metrics
```

[Grafana](http://localhost:3001) открывает готовую панель. Для локального примера логин и пароль — `admin`. [Prometheus](http://localhost:9090) собирает метрики каждые 15 секунд. В Loki запрос `{job="cpp-service"}` показывает логи сервиса. Promtail читает файлы драйвера json-file из `/var/lib/docker/containers` и отбирает записи по Docker-тегу. При нестандартном каталоге Docker измените путь монтирования в Compose.

В стеке также есть node-exporter, cAdvisor и Alertmanager. Правила срабатывают при повышенной загрузке CPU и потреблении памяти. Получатели уведомлений в Alertmanager не настроены. Стек предназначен для локальной разработки.

Для запуска отдельного примера логгера и остановки стека выполните

```sh
docker compose --profile demo up -d --build logging-sample
curl http://localhost:5000/api/Dummy/custom-logger
docker compose --profile demo down
```

## Сборка без Docker

```sh
sudo apt install g++ cmake make pkg-config libmicrohttpd-dev libjsoncpp-dev libcurl4-openssl-dev uuid-dev ca-certificates
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/observability
```

Отдельный пример запускается командой `./build/logging_sample`. Переменная `PORT` задаёт порт конкретного процесса. По умолчанию это 3000 для observability и 5000 для примера логгера.

## Поведение сервиса

- `GET /call?partner=demo` увеличивает счётчик партнёра и имитирует обработку в течение 0–2 секунд. Параметр `error=true` возвращает 500 после увеличения счётчика. По умолчанию партнёр — `unknown`.
- `GET /nocall?partner=demo` удаляет партнёра или возвращает 404. Статистика хранится в памяти процесса.
- `GET /infinite-loop` имитирует сбой и возвращает 500 без исчерпания памяти.
- `GET /metrics` отдаёт счётчики запросов и ошибок, гистограмму длительности, число партнёров, время опроса и метрики CPU и RSS процесса.

В отдельном терминале `./build/load_test --quick` генерирует нагрузку 10 секунд, `./build/load_test` — 60 секунд. Цель — 50 запросов в секунду на localhost:3000. Примерно 20% запросов идут на /nocall с новым партнёром. Для них ожидается 404. Тест выводит число неожиданных ответов и 95-й процентиль задержки.

## Логирование

Библиотека `custom_logger` подключена к сервису через [CMake](CMakeLists.txt). Контейнер `logging-sample` нужен только для отдельной демонстрации.

1. В [service.cpp](src/observability/service.cpp) обработчики `/call` и `/nocall` вызывают `log_event` в начале операции. При ошибке они вызывают её повторно с уровнем `ERROR`. Маршрут `/infinite-loop` сразу пишет ошибку.
2. Функция `log_event` формирует JSON, выводит его в stdout и передаёт ту же строку в `custom.info` или `custom.error`. При первом вызове `Logger::create` выбирает каналы на весь срок работы процесса.
3. В [logger.cpp](src/logging/logger.cpp) метод `Logger::write` добавляет уровень и уникальный UUID события. Все включённые каналы получают одну и ту же строку. Отправка в Telegram и по почте выполняется в фоне.
4. Promtail читает вывод контейнера и передаёт его в Loki. Метрики Prometheus и телеметрия Azure собираются отдельно через `record` и `track`.

Для проверки откройте [запрос с ошибкой](http://localhost:3000/call?partner=Vasya&error=true), затем в [Grafana Explore](http://localhost:3001/explore) выберите Loki и выполните запрос ниже. Он покажет только кастомные записи об ошибках для Vasya.

```logql
{job="cpp-service"} |= "[ERROR]" |= "Vasya"
```

### Настройка каналов

Сервис всегда пишет структурированные JSON-сообщения в stdout. По умолчанию кастомный логгер дополнительно выводит сообщение с уровнем и UUID. Чтобы оставить только JSON, задайте `USE_CUSTOM_LOGGER=false`. Для Docker Compose параметры можно задать в корневом файле `.env`. При прямом запуске передайте их через окружение процесса.

| Назначение | Переменные окружения |
| --- | --- |
| Telegram | `USE_TELEGRAM_LOGGER=true`, `TELEGRAM_BOT_TOKEN`, `TELEGRAM_CHAT_ID` |
| Email | `USE_EMAIL_LOGGER=true`, `SMTP_LOGIN`, `SMTP_PASSWORD`, `SMTP_TO` (адреса через запятую без пробелов) |
| SMTP с обязательным TLS | `SMTP_URL` по умолчанию равен `smtp://smtp.gmail.com:587` |
| Azure Application Insights | `APPLICATIONINSIGHTS_CONNECTION_STRING` с полями `InstrumentationKey` и при необходимости `IngestionEndpoint` |

Внешние каналы отключены по умолчанию. При включении они получают также информационные сообщения с именем партнёра. Демо вызывает три комбинации каналов. Ответ означает, что вызовы выполнены, подтверждение доставки не ожидается. Ошибки доставки пишутся в stderr. Общая очередь вмещает 512 заданий. При переполнении новые задания отбрасываются, при остановке оставшиеся в очереди теряются.

Для Azure сервис формирует запросы, сообщения, сведения об ошибках и три пользовательские метрики через API ingestion. Сервис не отправляет в Azure автоматическую телеметрию зависимостей и производительности.

Пример использования библиотеки

```cpp
#include "logger.hpp"
using namespace logging;
auto logger = Logger::create(Channel::Console | Channel::Email);
logger.info("Started");
logger.error("Request failed");
logger.critical("Service unavailable");
```
