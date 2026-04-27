// ########################################################################################################
// --- BIBLIOTECAS ---
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <getopt.h>
#include <sys/stat.h>

// ########################################################################################################
// --- CONFIG FAT 16 ---
#define SIZE_NOME 12 // Tamanho máximo para nomes de arquivos (padrão: 12)
#define TAMANHO_BLOCO 512 // Tamanho de cada bloco de memória (padrão: 512)
#define QTD_BLOCOS 2880 // Quantidade de blocos (1.44 MB / 512 B) (padrão: 2880)
                        // Valor alternativo: 65536
#define SETORES_FAT 9 // Quantidade de setores FAT (padrão: 9)
#define SETORES_DIR 14 // Quantidade de setores para armazenar diretório (padrão: 14)
#define QTD_DATA (QTD_BLOCOS - 1 - SETORES_FAT - SETORES_DIR) // Calcula quanto de data cabe (padrão: 2856)
#define MAX_ARQUIVOS 224 // Quantidade máxima de arquivos (padrão: 224)
                         // Valor alternativo: 512

// --- CONFIG DOS CLUSTERS
#define CLUSTER_LIVRE 0x0000 // Cluster livre no FAT16
#define CLUSTER_EOF 0xFFF8 // EOF do FAT16

// --- CONFIG DO PROGRAMA ---
#define BUFFER_SIZE 512 // Tamanho do buffer de leitura e escrita

// ########################################################################################################

// Estrutura do diretório de um arquivo
typedef struct {
    char nome[SIZE_NOME]; // Nome do arquivo, padrão 12 bits para o nome (13 é para o terminador '\0')
    uint16_t primeiro_bloco; // Primeiro bloco, para saber onde o arquivo começa, 16 bits para caber até 2880 blocos
    uint32_t tamanho; // Tamanho do arquivo, para saber quando o arquivo termina, 32 bits para caber até 4GB de tamanho
} Diretorio;

// Estrutura do pseudodisco que armazena os arquivos
typedef struct {
    Diretorio dir[MAX_ARQUIVOS]; // Armazena os arquivos dentro do disco, padrão até 224 arquivos
    uint8_t data[QTD_DATA][TAMANHO_BLOCO]; // Os dados propriamente ditos, cada linha é um cluster de 512 bytes por padrão
    uint16_t fat[QTD_BLOCOS]; // Tabela fat, cada índice é o número do cluster que contém valor para o próximo cluster, formando cadeias de clusters
} PseudoDisco;

// ########################################################################################################
// --- UTILITARIOS ---

// Retorna tamanho do arquivo em bytes
// Retorna -1 se der erro
long tamanhoArquivo(const char *caminho) {
    struct stat st;
    if (stat(caminho, &st) != 0) {
        return -1; // ERRO
    }

    return st.st_size;
}

// Verifica se um arquivo tem uma extensão no final dele
int temExtensao(const char *nome, const char *ext) {
    size_t nome_len = strlen(nome);
    size_t ext_len = strlen(ext);

    if (nome_len < ext_len) {
        return 0;
    }

    const char *sufixo = nome + nome_len - ext_len;
    for (size_t i = 0; i < ext_len; i++) {
        char a = sufixo[i]; 
        char b = ext[i];

        if (a >= 'A' && a <= 'Z') a += 32;
        if (b >= 'A' && b <= 'Z') b += 32;

        if (a != b) return 0;
    }

    return 1;
}

// ########################################################################################################
// --- OPERAÇÕES FAT ---

// Inicializa o pseudodisco com valores
void inicializarDisco(PseudoDisco *disc) {
    memset(disc, 0, sizeof(PseudoDisco)); // Tudo começa com 0
    disc->fat[0] = 0xFFF8; // Reservado
    disc->fat[1] = 0xFFFF; // Reservado
}

// Função essencial que encontra qual é o próximo cluster livre dentro da tabela FAT
// Retorna -1 se tiver cheio
int acharClusterLivre(PseudoDisco *disc) {
    // Clusters 0 e 1 são reservados, por isso armazenamento começa a partir do cluster 2
    for (int i = 2; i < QTD_BLOCOS; i++) {
        if (disc->fat[i] == CLUSTER_LIVRE) { // Se cluster tiver valor livre, retorna indice do cluster
            return i; // Encontrou!
        }
    }

    return -1; // Não encontrou!
}

// Procura o índice de um arquivo específico dentro do array diretório
// Retorna -1 se não encontrar indice
int acharIndiceArquivo(PseudoDisco *disc, const char *nomeArq) {
    for (int i = 0; i < MAX_ARQUIVOS; i++) {
        if (strcmp(disc->dir[i].nome, nomeArq) == 0){ // Compara se é exatamente o mesmo nome
            return i; // Encontrou!
        }
    }

    return -1; // Não encontrou!
}

// Retorna índice de entrada vazia no diretório
// Retorna -1 se tiver cheio
int acharEntradaLivre(PseudoDisco *disc) {
    for (int i = 0; i < MAX_ARQUIVOS; i++) {
        if (disc->dir[i].nome[0] == '\0') {
            return i; // Encontrou!
        }
    }

    return -1; // Não encontrou!
}

// Verifica espaço livre em bytes
uint32_t espacoLivre(PseudoDisco *disc) {
    int livres = 0;
    
    for (int i = 2; i < QTD_BLOCOS; i++) {
        if (disc->fat[i] == CLUSTER_LIVRE) {
            livres++;
        }
    }

    return livres * TAMANHO_BLOCO;
}

// ########################################################################################################
// --- OPERAÇÕES DISCO ---

// Grava um arquivo a partir de seu caminho para o disco
int gravarDisco(PseudoDisco *disc, const char *caminho) {
    char nome[BUFFER_SIZE];

    // Adiciona extensão se não tem
    if (temExtensao(caminho, ".img")) {
        snprintf(nome, sizeof(nome), "%s", caminho);
    } else {
        snprintf(nome, sizeof(nome), "%s.img", caminho);
    }

    FILE *arq = fopen(nome, "wb"); // Abre apra escrita binária
    if (arq == NULL) {
        perror("Erro ao gravar disco");
        return 0;
    }

    size_t bytes_escritos = fwrite(disc, sizeof(PseudoDisco), 1, arq);
    if (bytes_escritos != 1) {
        perror("Erro ao gravar o disco");
        return 0;
    }

    fclose(arq);

    printf("Disco gravado: %s\n", nome);
    return 1; // Sucesso!
}

// Carrega o disco com os arquivos
int carregarDisco(PseudoDisco *disc, const char *caminho) {
    FILE *arq = fopen(caminho, "rb"); // Abre pra leitura binária
    if (arq == NULL) {
        perror("Erro ao abrir disco");
        return 0;
    }

    size_t bytes_lidos = fread(disc, sizeof(PseudoDisco), 1, arq);
    if (bytes_lidos != 1) {
        perror("Erro ao ler o disco");
        return 0;
    }

    fclose(arq);
    return 1;
}

// ########################################################################################################
// --- OPERAÇÕES DE ARQUIVO ---

int salvarArquivo(PseudoDisco *disc, const char *caminho) {
    // Extrai apenas o nome do arquivo do caminho
    const char *nome = strrchr(caminho, '/');
    nome =  nome ?
            nome + 1 :
            caminho;

    // Checa se o nome não ultrapassa o tamanho do nome de arquivo
    if (strlen(nome) >= SIZE_NOME) {
        fprintf(stderr, "Erro: nome '%s' excede %d caracteres\n", nome, SIZE_NOME - 1);
        return 0;
    }

    // Checa se o arquivo já não existe dentro do disco
    if (acharIndiceArquivo(disc, nome) != -1) {
        fprintf(stderr, "Erro: arquivo '%s' já existe no disco\n", nome);
        return 0;
    }

    // Verifica se o disco tem alguma entrada livre para novo arquivo
    int indice = acharEntradaLivre(disc);
    if (indice == -1) {
        fprintf(stderr, "Erro: diretório cheio, máx: %d arquivos\n", MAX_ARQUIVOS);
        return 0;
    }

    // Valida o tamanho do arquivo
    long tamanho = tamanhoArquivo(caminho);
    if (tamanho < 0) {
        perror("Erro ao obter tamanho");
        return 0;
    }

    // Verifica se o disco tem espaço livre
    if (tamanho > (long) espacoLivre(disc)) {
        fprintf(stderr, "Erro: sem espaço, necessário: %ld B, disponível %ld B\n", tamanho, (long) espacoLivre(disc));
        return 0;
    }

    FILE *arq = fopen(caminho, "rb"); // Abre arquivo pra leitura binária
    if (arq == NULL) {
        perror("Erro ao abrir arquivo");
        return 0;
    }

    // Armazena no struct o nome e o tamanho do arquivo passado como parâmetro
    strncpy(disc->dir[indice].nome, nome, SIZE_NOME - 1); // Copia até o limite de tamanho do nome
    disc->dir[indice].tamanho = (uint32_t) tamanho; // Obtém tamanho do arquivo

    uint32_t restante = (uint32_t) tamanho; // Restante conta quanto falta para copiar

    int primeiro = -1; // Guarda o índice do primeiro cluster do arquivo
    int anterior = -1; // Guarda o cluster anterior para formar as cadeias de cluster

    while (restante > 0) {
        int cluster = acharClusterLivre(disc); // Procura cluster 
        if (cluster == -1) { // Verifica se algum cluster não estorou o limite
            fprintf(stderr, "Erro: disco cheio durante a escrita\n");
            fclose(arq);
            return 0; // Nenhum cluster livre encontrado!
        }

        if (primeiro == -1) {
            primeiro = cluster; // Salva primeiro cluster livre encontrado como o início da cadeia
        }

        if (anterior != -1) {
            disc->fat[anterior] = (uint16_t) cluster; // O cluster anterior aponta para o cluster atual, exatamente como a fat funciona
        }

        // Calcula quantos bytes copiar para o cluster
        uint32_t bytes = restante < TAMANHO_BLOCO ? 
                         restante : 
                         TAMANHO_BLOCO; 

        // Conta quantos bytes foram lidos
        size_t lido = fread(disc->data[cluster - 2], 1, bytes, arq);
        if (lido != bytes) {
            perror("Erro ao ler arquivo");
            fclose(arq);
            return 0;
        }

        // O último cluster que armazena o pedaço do arquivo recebe EOF para indicar que é o fim, 
        // se não o próximo arquivo sobreescreveria esse cluster ocasionando corrupção do arquivo
        disc->fat[cluster] = CLUSTER_EOF;

        anterior = cluster; // Anterior recebe o cluster atual
        restante -= bytes; // Diminui o restante em n bytes até chegar a 0 (fim da iteração)
    }

    disc->dir[indice].primeiro_bloco = (uint16_t) primeiro; // Salva o primeiro cluster, importante para poder reconstruir o arquivo a partir de cadeias de clusters partindo do primeiro cluster

    fclose(arq);

    printf("Salvo: '%s' (%ld bytes, %ld cluster(s))\n", 
            nome, tamanho, (tamanho + TAMANHO_BLOCO - 1) / TAMANHO_BLOCO);
    return 1; // Sucesso
}

// Utilitário que apaga arquivo guardado no disco (para tirar do disco e liberar espaço)
int deletarArquivo(PseudoDisco *disc, const char *nome) {
    int indice = acharIndiceArquivo(disc, nome); // Procura índice do arquivo
    if (indice == -1) {
        fprintf(stderr, "Erro: '%s' não encontrado no disco\n", nome);
        return 0;
    }

    // Encontra o primeiro cluster
    uint16_t cluster = disc->dir[indice].primeiro_bloco;

    // Percorre a cadeia até o cluster de fim de arquivo
    while (cluster < CLUSTER_EOF) {
        uint16_t proximo = disc->fat[cluster]; // Salva o próximo cluster antes de apagar
        disc->fat[cluster] = CLUSTER_LIVRE; // Libera cluster
        cluster = proximo;
    }

    // Remove a entrada no diretório
    memset(&disc->dir[indice], 0, sizeof(Diretorio));
    printf("Removido do disco: '%s'\n", nome);

    return 1;
}

// Extrai arquivo, removendo ele do disco e reconstruindo para o
int extrairArquivo(PseudoDisco *disc, const char *nomeArq, const char *destinoArq, int apagar) {
    int indice = acharIndiceArquivo(disc, nomeArq); // Procura indice do arquivo
    if (indice == -1) {
        fprintf(stderr, "Erro: '%s' não encontrado no disco\n", nomeArq);
        return 0;
    }

    // Abre arquivo de saída
    FILE *arq = fopen(destinoArq, "wb");
    if (arq == NULL) {
        perror("Erro ao criar arquivo de destino");
        return 0;
    }

    // Encontra o primeiro cluster e o tamanho do arquivo
    uint16_t cluster = disc->dir[indice].primeiro_bloco;
    uint32_t restante = disc->dir[indice].tamanho;

    // Percorre a cadeia até o cluster de fim de arquivo e o restante não for 0
    while (cluster < CLUSTER_EOF && restante > 0) {
        // Calcula quantos bytes copiar para o cluster
        uint32_t bytes = restante < TAMANHO_BLOCO ? 
                         restante : 
                         TAMANHO_BLOCO;

        size_t bytes_escritos = fwrite(disc->data[cluster - 2], 1, bytes, arq);
        if (bytes_escritos != bytes) {
            perror("Erro ao escrever arquivo");
            fclose(arq);
            return 0;
        }

        restante -= bytes; // Reduz os bytes restantes até o fim da iteração
        cluster = disc->fat[indice]; // Avança na cadeia
    }

    fclose(arq);
    printf("Extraído: '%s' -> '%s'\n", nomeArq, destinoArq);

    // Flag que permite extrair e apagar o arquivo, liberando espaço na FAT
    if (apagar) {
        // Percorre e libera a cadeia
        deletarArquivo(disc, nomeArq);
    }

    return 1;
}

// Função utilitária para exibir informações detalhadas sobre o disco
void exibirEspaco(PseudoDisco *disc) {
    int livres = 0;
    int usados = 0;

    for (int i = 2; i < QTD_BLOCOS; i++) {
        if (disc->fat[i] == CLUSTER_LIVRE) {
            livres++; // Conta clusters livres
        } else {
            usados++; // Conta clusters usados
        }
    }

    // Calcula porcentagens
    int total = QTD_DATA - 2; // clusters disponíveis para dados, ignora os clusters reservados

    // Calcula a quantidade bytes para divisão de porcentagem ser precisa
    long total_bytes = (long) total * TAMANHO_BLOCO;
    long usados_bytes = (long) usados * TAMANHO_BLOCO;
    long livres_bytes = total_bytes - usados_bytes;

    // Calcula a porcentagem
    double pct_uso = (usados * 100.0) / total;
    double pct_liv = 100.0 - pct_uso;

    // Informação sobre o disco
    printf("Espaço total:      %ld KB\n", total_bytes / 1024);
    printf("Espaço usado:      %ld KB (%.1f%%)\n", usados_bytes / 1024, pct_uso);
    printf("Espaço livre:      %ld KB (%.1f%%)\n", livres_bytes / 1024, pct_liv);

    // Barra visual
    int barra = 40; // 40 Caracteres, tamanho da barra
    int preenchido = (int)(pct_uso * barra / 100.0);
    
    printf("[");
    for (int i = 0; i < barra; i++) {
        printf(i < preenchido ? "#" : "-");
    }
    printf("] %.1f%%\n", pct_uso);
}

// Lista todos os nomes dos arquivos guardados dentro do disco
void listarArquivos(PseudoDisco *disc) {
    int count = 0;

    printf("%-6s %-13s %-20s %-10s\n", "Pos", "Nome", "Tamanho (B)", "Clusters");
    printf("%-6s %-13s %-20s %-10s\n", "-----", "------------", "-------------------", "--------");

    for (int i = 0; i < MAX_ARQUIVOS; i++) {
        if (disc->dir[i].nome[0] == '\0') continue;
        
        uint32_t tam = disc->dir[i].tamanho;
        uint32_t clusters = (tam + TAMANHO_BLOCO - 1) / TAMANHO_BLOCO;

        printf("%-6d %-13s %-20u %-10u\n", count+1, disc->dir[i].nome, tam, clusters);

        count++;
    }

    printf("\nArquivos totais:   %d\n", count);
    exibirEspaco(disc);
}

/// ########################################################################################################
// --- PROGRAMA PRINCIPAL ---

// Exibição das informações de ajuda sobre o programa
void exibirAjuda(const char *prog) {
    printf("Uso: %s --new <disco.img>\n", prog);
    printf("     %s --save <disco.img> <arquivo>\n", prog);
    printf("     %s --extract <disco.img> <nome> <destino>\n", prog);
    printf("     %s --delete <disco.img> <nome>\n", prog);
    printf("     %s --list <disco.img>\n\n", prog);

    printf("Simulador de disco FAT16 em arquivo .img (1.44 MB).\n\n");

    printf("Modos:\n");
    printf("  -n, --new     <disco>           Cria disco vazio\n");
    printf("  -s, --save    <disco> <arquivo> Copia arquivo para o disco\n");
    printf("  -x, --extract <disco> <nome> <destino>\n");
    printf("                                  Extrai arquivo do disco\n");
    printf("  -X, --move    <disco> <nome> <destino>\n");
    printf("                                  Extrai e remove do disco\n");
    printf("  -d, --delete  <disco> <nome>    Remove arquivo do disco\n");
    printf("  -l, --list    <disco>           Lista arquivos no disco\n");
    printf("  -h, --help                      Exibe esta ajuda\n\n");

    printf("Exemplo:\n");
    printf("  %s --new meu_disco\n", prog);
    printf("  %s --save meu_disco.img documento.pdf\n", prog);
    printf("  %s --list meu_disco.img\n", prog);
    printf("  %s --extract meu_disco.img documento.pdf ./recuperado/\n", prog);
}

// Struct para guardar as opções do terminal CLI
static struct option opcoes[] = {
    {"new",     required_argument, 0, 'n'},
    {"save",    required_argument, 0, 's'},
    {"extract", required_argument, 0, 'x'},
    {"move",    required_argument, 0, 'X'},
    {"delete",  required_argument, 0, 'd'},
    {"list",    required_argument, 0, 'l'},
    {"help",    no_argument,       0, 'h'},
    {0, 0, 0, 0}
};

int main(int argc, char *argv[]) {
    // Static (heap) porque no stack, o tamanho do tipo causa stack overflow
    static PseudoDisco disc;

    if (argc < 2) {
        fprintf(stderr, "Uso: %s --help\n", argv[0]);
        return 1;
    }

    int opt;
    while ((opt = getopt_long(argc, argv, "n:s:x:X:d:l:h", opcoes, NULL)) != -1) {
        switch (opt) {

            case 'n': // Novo arquivo de disco img
                inicializarDisco(&disc);
                gravarDisco(&disc, optarg);
                return 0;

            case 's': // Salva arquivo dentro do arquivo de disco
                if (optind >= argc) {
                    fprintf(stderr, "Erro: --save requer <disco> <arquivo>\n");
                    return 1;
                }
                if (!carregarDisco(&disc, optarg)) return 1;
                if (!salvarArquivo(&disc, argv[optind])) return 1;
                if (!gravarDisco(&disc, optarg)) return 1;
                return 0;

            case 'x': // Extrai ou move arquivo do disco
            case 'X':
                if (optind + 1 >= argc) {
                    fprintf(stderr, "Erro: --%s requer <disco> <nome> <destino>\n",
                            opt == 'x' ? "extract" : "move");
                    return 1;
                }
                if (!carregarDisco(&disc, optarg)) return 1;
                extrairArquivo(&disc, argv[optind], argv[optind + 1], opt == 'X');
                if (opt == 'X') gravarDisco(&disc, optarg);
                return 0;

            case 'd': // Apaga arquivo do disco
                if (optind >= argc) {
                    fprintf(stderr, "Erro: --delete requer <disco> <nome>\n");
                    return 1;
                }
                if (!carregarDisco(&disc, optarg)) return 1;
                {
                    int index = acharIndiceArquivo(&disc, argv[optind]);
                    if (index == -1) {
                        fprintf(stderr, "Erro: '%s' não encontrado\n", argv[optind]);
                        return 1;
                    }

                    uint16_t cluster = disc.dir[index].primeiro_bloco;
                    while (cluster < CLUSTER_EOF) {
                        uint16_t prox = disc.fat[cluster];
                        disc.fat[cluster] = CLUSTER_LIVRE;
                        cluster = prox;
                    }
                    memset(&disc.dir[index], 0, sizeof(Diretorio));
                    printf("Removido: '%s'\n", argv[optind]);
                }
                gravarDisco(&disc, optarg);
                return 0;

            case 'l': // Lista arquivos no disco
                if (!carregarDisco(&disc, optarg)) return 1;
                listarArquivos(&disc);
                return 0;

            case 'h': // Exibe ajuda
                exibirAjuda(argv[0]);
                return 0;

            case '?': // Argumento desconhecido
                fprintf(stderr, "Use %s --help\n", argv[0]);
                return 1;
        }
    }

    fprintf(stderr, "Nenhuma ação especificada. Use %s --help\n", argv[0]);
    return 1;
}