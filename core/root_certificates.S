	.section .rodata
	.global root_certificates_pem
root_certificates_pem:
	.incbin ROOT_CERTIFICATES_FILE
	.byte 0
root_certificates_pem_end:

	.global root_certificates_size
	.balign 4
root_certificates_size:
	.word root_certificates_pem_end - root_certificates_pem
