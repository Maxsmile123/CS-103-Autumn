# Выведите топ 7 самых тяжёлых файлов в диапазоне от 1 до 100 МВ
find . -type f -size +1048575c -size -104857601c -printf "%s %p\n" | sort -nr | head -n 7
