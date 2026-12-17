#include "oir_ast_artifact.h"

#include "diagnostics.h"
#include "oir_ast_node_table.h"
#include "oir_ast_tlv.h"
#include "oir_source_map.h"

#include <string.h>

OirStatus oir_ast_artifact_write_frontend_ast(
    const ASTNode* root,
    const OirAstPointerIndexEntry* index_entries,
    size_t index_capacity,
    uint32_t node_count,
    OirAstNodeRecord* records,
    size_t records_capacity,
    uint8_t* field_data,
    size_t field_capacity,
    uint8_t* string_table,
    size_t string_capacity,
    uint8_t* payload_scratch,
    size_t payload_capacity,
    uint8_t* artifact_output,
    size_t artifact_capacity,
    uint64_t job_id,
    size_t* out_written,
    OirAstFrontendRequirements* out_requirements
) {
    OirAstFrontendRequirements req;
    OirArtifactHeader header;
    OirSectionInput section;
    size_t payload_length=0u;
    size_t artifact_required;
    OirStatus status;

    if(out_written) *out_written=0u;
    if(out_requirements) memset(out_requirements,0,sizeof(*out_requirements));
    if(!out_written || !records || !payload_scratch || !artifact_output) {
        return OIR_STATUS_INVALID_ARGUMENT;
    }
    status=oir_ast_frontend_measure(root,index_entries,index_capacity,node_count,&req);
    if(status!=OIR_STATUS_OK) return status;
    if(out_requirements) *out_requirements=req;
    if(req.payload_size>SIZE_MAX-OIR_HEADER_SIZE-OIR_SECTION_HEADER_SIZE) {
        return OIR_STATUS_OVERFLOW;
    }
    artifact_required=OIR_HEADER_SIZE+OIR_SECTION_HEADER_SIZE+req.payload_size;
    if(records_capacity<node_count || field_capacity<req.field_data_length ||
        string_capacity<req.string_table_length || payload_capacity<req.payload_size ||
        artifact_capacity<artifact_required ||
        (req.field_data_length && !field_data) ||
        (req.string_table_length && !string_table)) {
        return OIR_STATUS_BUFFER_TOO_SMALL;
    }

    status=oir_ast_frontend_write_payload(root,index_entries,index_capacity,node_count,
        records,records_capacity,field_data,field_capacity,string_table,string_capacity,
        payload_scratch,payload_capacity,&payload_length,&req);
    if(status!=OIR_STATUS_OK) return status;

    memset(&header,0,sizeof(header));
    header.container_major=OIR_CONTAINER_MAJOR;
    header.container_minor=OIR_CONTAINER_MINOR;
    header.artifact_kind=OIR_KIND_AST;
    header.payload_schema_major=1u;
    header.payload_schema_minor=0u;
    header.producer_stage_id=OCC_STAGE_PARSER;
    header.validity=OIR_VALIDITY_VALID;
    header.job_id=job_id;

    memset(&section,0,sizeof(section));
    section.type=OIR_SECTION_PAYLOAD;
    section.version=1u;
    section.flags=OIR_SECTION_FLAG_REQUIRED;
    section.data=payload_scratch;
    section.length=(uint64_t)payload_length;

    status=oir_artifact_write(artifact_output,artifact_capacity,&header,&section,1u,out_written);
    if(status!=OIR_STATUS_OK) *out_written=0u;
    return status;
}


static uint32_t ast_artifact_read_u32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
        ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint64_t ast_artifact_read_u64(const uint8_t* p) {
    return (uint64_t)ast_artifact_read_u32(p) |
        ((uint64_t)ast_artifact_read_u32(p + 4) << 32);
}
static int ast_artifact_optional_span_field(
    const OirAstNodeTableView* ast, uint32_t node_index, uint16_t field_id,
    uint8_t expected_type, uint32_t expected_length, OirAstTlvField* out_field
) {
    OirStatus status = oir_ast_node_table_get_field(ast, node_index, field_id, out_field);
    if (status == OIR_STATUS_INVALID_ARGUMENT) return 0;
    if (status != OIR_STATUS_OK || out_field->value_type != expected_type ||
        out_field->value_length != expected_length) return -1;
    return 1;
}

OirStatus oir_ast_artifact_write_frontend_ast_with_source_map(
    const ASTNode* root,
    const OirAstPointerIndexEntry* index_entries,
    size_t index_capacity,
    uint32_t node_count,
    OirAstNodeRecord* records,
    size_t records_capacity,
    uint8_t* field_data,
    size_t field_capacity,
    uint8_t* string_table,
    size_t string_capacity,
    uint8_t* payload_scratch,
    size_t payload_capacity,
    uint32_t source_id,
    uint64_t source_length,
    OirSourceMapSpan* span_records,
    size_t span_capacity,
    uint8_t* source_map_scratch,
    size_t source_map_capacity,
    uint8_t* artifact_output,
    size_t artifact_capacity,
    uint64_t job_id,
    size_t* out_written,
    size_t* out_required_capacity,
    OirAstFrontendRequirements* out_requirements
) {
    OirAstFrontendRequirements requirements;
    OirAstNodeTableView ast_view;
    OirSourceMapSource source_record;
    OirArtifactHeader header;
    OirSectionInput sections[2];
    size_t payload_length = 0u, source_map_length = 0u, required;
    uint32_t span_count = 0u, i;
    OirStatus status;

    if (out_written) *out_written = 0u;
    if (out_required_capacity) *out_required_capacity = 0u;
    if (out_requirements) memset(out_requirements, 0, sizeof(*out_requirements));
    if (!out_written || !out_required_capacity || !records || !payload_scratch ||
        !source_map_scratch || !artifact_output || !span_records || source_id == 0u)
        return OIR_STATUS_INVALID_ARGUMENT;

    status = oir_ast_frontend_measure(root, index_entries, index_capacity,
        node_count, &requirements);
    if (status != OIR_STATUS_OK) return status;
    if (out_requirements) *out_requirements = requirements;
    if (records_capacity < node_count || span_capacity < node_count ||
        field_capacity < requirements.field_data_length ||
        string_capacity < requirements.string_table_length ||
        payload_capacity < requirements.payload_size ||
        (requirements.field_data_length && !field_data) ||
        (requirements.string_table_length && !string_table))
        return OIR_STATUS_BUFFER_TOO_SMALL;

    status = oir_ast_frontend_write_payload(root, index_entries, index_capacity,
        node_count, records, records_capacity, field_data, field_capacity,
        string_table, string_capacity, payload_scratch, payload_capacity,
        &payload_length, &requirements);
    if (status != OIR_STATUS_OK) return status;
    status = oir_ast_node_table_open(payload_scratch, payload_length, &ast_view);
    if (status != OIR_STATUS_OK || ast_view.node_count != node_count)
        return OIR_STATUS_INVALID_SECTION;

    for (i = 0u; i < ast_view.node_count; ++i) {
        OirAstNodeRecord node_record;
        OirAstTlvField start_offset, end_offset, end_line, end_column, source;
        int f0, f1, f2, f3, f4, present;
        status = oir_ast_node_table_get(&ast_view, i, &node_record);
        if (status != OIR_STATUS_OK) return status;
        f0 = ast_artifact_optional_span_field(&ast_view, i, 0xFFF0u,
            OIR_AST_VALUE_U64, 8u, &start_offset);
        f1 = ast_artifact_optional_span_field(&ast_view, i, 0xFFF1u,
            OIR_AST_VALUE_U64, 8u, &end_offset);
        f2 = ast_artifact_optional_span_field(&ast_view, i, 0xFFF2u,
            OIR_AST_VALUE_U32, 4u, &end_line);
        f3 = ast_artifact_optional_span_field(&ast_view, i, 0xFFF3u,
            OIR_AST_VALUE_U32, 4u, &end_column);
        f4 = ast_artifact_optional_span_field(&ast_view, i, 0xFFF4u,
            OIR_AST_VALUE_U32, 4u, &source);
        if (f0 < 0 || f1 < 0 || f2 < 0 || f3 < 0 || f4 < 0)
            return OIR_STATUS_INVALID_SECTION;
        present = f0 + f1 + f2 + f3 + f4;
        if (present == 0) continue;
        if (present != 5 || node_record.start_line == 0u ||
            node_record.start_column == 0u ||
            ast_artifact_read_u32(source.value) != source_id)
            return OIR_STATUS_INVALID_SECTION;
        span_records[span_count].source_id = source_id;
        span_records[span_count].ast_node_id = node_record.node_id;
        span_records[span_count].start_offset = ast_artifact_read_u64(start_offset.value);
        span_records[span_count].end_offset = ast_artifact_read_u64(end_offset.value);
        span_records[span_count].start_line = node_record.start_line;
        span_records[span_count].start_column = node_record.start_column;
        span_records[span_count].end_line = ast_artifact_read_u32(end_line.value);
        span_records[span_count].end_column = ast_artifact_read_u32(end_column.value);
        ++span_count;
    }

    source_record.source_id = source_id;
    source_record.flags = 0u;
    source_record.source_length = source_length;
    source_record.ast_node_count = ast_view.node_count;
    status = oir_source_map_write(source_map_scratch, source_map_capacity,
        &source_record, 1u, span_records, span_count, NULL, 0u, &source_map_length);
    if (status != OIR_STATUS_OK) return status;

    if (payload_length > SIZE_MAX - OIR_HEADER_SIZE -
            2u * OIR_SECTION_HEADER_SIZE ||
        source_map_length > SIZE_MAX - OIR_HEADER_SIZE -
            2u * OIR_SECTION_HEADER_SIZE - payload_length)
        return OIR_STATUS_OVERFLOW;
    required = OIR_HEADER_SIZE + 2u * OIR_SECTION_HEADER_SIZE +
        payload_length + source_map_length;
    *out_required_capacity = required;
    if (artifact_capacity < required) return OIR_STATUS_BUFFER_TOO_SMALL;

    memset(&header, 0, sizeof(header));
    header.container_major = OIR_CONTAINER_MAJOR;
    header.container_minor = OIR_CONTAINER_MINOR;
    header.artifact_kind = OIR_KIND_AST;
    header.payload_schema_major = 1u;
    header.payload_schema_minor = 0u;
    header.producer_stage_id = OCC_STAGE_PARSER;
    header.validity = OIR_VALIDITY_VALID;
    header.job_id = job_id;

    memset(sections, 0, sizeof(sections));
    sections[0].type = OIR_SECTION_PAYLOAD;
    sections[0].version = 1u;
    sections[0].flags = OIR_SECTION_FLAG_REQUIRED;
    sections[0].data = payload_scratch;
    sections[0].length = (uint64_t)payload_length;
    sections[1].type = OIR_SECTION_SOURCE_MAP;
    sections[1].version = OIR_SOURCE_MAP_VERSION;
    sections[1].flags = OIR_SECTION_FLAG_REQUIRED;
    sections[1].data = source_map_scratch;
    sections[1].length = (uint64_t)source_map_length;
    status = oir_artifact_write(artifact_output, artifact_capacity, &header,
        sections, 2u, out_written);
    if (status != OIR_STATUS_OK) *out_written = 0u;
    return status;
}


OirStatus oir_ast_artifact_read_frontend_ast(
    const uint8_t* artifact_bytes,
    size_t artifact_length,
    ASTNode** node_storage,
    size_t node_capacity,
    uint32_t* incoming_counts,
    size_t incoming_capacity,
    uint8_t* visited,
    size_t visited_capacity,
    OirAstGraphStackEntry* graph_stack,
    size_t graph_stack_capacity,
    ASTNode** out_root
) {
    OirArtifactView artifact;
    OirSectionView section, payload_section;
    OirSourceMapView source_map;
    OirStatus status;
    uint32_t i;
    int found_payload=0, found_source_map=0;

    if(out_root) *out_root=NULL;
    if(!out_root) return OIR_STATUS_INVALID_ARGUMENT;
    status=oir_artifact_open(artifact_bytes,artifact_length,&artifact);
    if(status!=OIR_STATUS_OK) return status;
    if(artifact.header.artifact_kind!=OIR_KIND_AST ||
        artifact.header.payload_schema_major!=1u ||
        artifact.header.payload_schema_minor!=0u ||
        artifact.header.producer_stage_id!=OCC_STAGE_PARSER ||
        artifact.header.validity!=OIR_VALIDITY_VALID) {
        return OIR_STATUS_INVALID_HEADER;
    }

    memset(&payload_section,0,sizeof(payload_section));
    memset(&source_map,0,sizeof(source_map));
    for(i=0;i<artifact.section_count;i++) {
        status=oir_artifact_get_section(&artifact,i,&section);
        if(status!=OIR_STATUS_OK) return status;
        if(section.type==OIR_SECTION_PAYLOAD) {
            if(found_payload) return OIR_STATUS_DUPLICATE_PAYLOAD;
            found_payload=1;
            if(section.version!=1u) return OIR_STATUS_UNSUPPORTED_VERSION;
            if((section.flags&OIR_SECTION_FLAG_REQUIRED)==0u) {
                return OIR_STATUS_INVALID_SECTION;
            }
#if SIZE_MAX < UINT64_MAX
            if(section.length>(uint64_t)SIZE_MAX) return OIR_STATUS_OVERFLOW;
#endif
            payload_section=section;
        } else if(section.type==OIR_SECTION_SOURCE_MAP) {
            if(found_source_map) return OIR_STATUS_INVALID_SECTION;
            found_source_map=1;
            if(section.version!=OIR_SOURCE_MAP_VERSION ||
                (section.flags&OIR_SECTION_FLAG_REQUIRED)==0u ||
                section.length>(uint64_t)SIZE_MAX ||
                oir_source_map_open(section.data,(size_t)section.length,
                    &source_map)!=OIR_STATUS_OK)
                return OIR_STATUS_INVALID_SECTION;
        }
    }
    if(!found_payload) return OIR_STATUS_MISSING_PAYLOAD;
    return oir_ast_frontend_read_payload(payload_section.data,
        (size_t)payload_section.length,node_storage,node_capacity,
        incoming_counts,incoming_capacity,visited,visited_capacity,
        graph_stack,graph_stack_capacity,out_root);
}
