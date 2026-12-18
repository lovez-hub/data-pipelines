# Data Pipelines

Библиотека для обработки данных на C++23. Оператор `|` связывает этапы чтения, фильтрации, преобразования, группировки и объединения по ключу. Адаптеры `DropNullopt` и `SplitExpected` обрабатывают пропущенные значения и разделяют успешные результаты и ошибки.

Решение учебной задачи ИТМО. Реализация находится в [lib/processing.h](lib/processing.h).

## Сборка и запуск примера

Нужны CMake 3.20+ и компилятор C++23 с поддержкой `std::expected`.

```sh
cmake -S . -B build
cmake --build build
printf 'one two one\n' | ./build/data-pipelines
```

Программа разбивает строки на слова и подсчитывает их частоту. В этом примере `one` встречается дважды, `two` — один раз.

## Тесты

Для сборки тестов установите GoogleTest с GoogleMock так, чтобы CMake находил пакет `GTest`.

```sh
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
```
