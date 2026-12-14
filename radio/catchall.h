#pragma once

// Hotspot odpowiada pod każdym adresem IP. Telefon połączony z hotspotem wysyła pakiety do dowolnego
// adresu przez bramę, czyli przez radio; radio niczego nie przekazuje dalej, więc bez tej sztuczki
// wpisanie w przeglądarce numeru (zamiast nazwy, którą załatwia DNS hotspotu) kończyło się niczym.
// Tu każdy pakiet TCP/UDP z hotspotu do obcego adresu dostaje adres radia, a odpowiedź wraca
// z adresem, pod który telefon pisał. Dzięki temu strona konfiguracji otwiera się po wpisaniu
// czegokolwiek, a zapytania DNS do serwera ustawionego w telefonie na stałe też trafiają do radia.
namespace catchall {

// Wołaj raz, po uruchomieniu hotspotu.
void begin();

}  // namespace catchall
